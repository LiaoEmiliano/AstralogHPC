#include "astralog_pipeline.hpp"
#include "astralog_data.hpp"
#include "astralog_rules.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace astralog::pipeline {

using json = nlohmann::json;

// ── anonymous helpers ────────────────────────────────────────────────────────

namespace {

struct TimestampGroup {
  std::string timestamp;
  std::vector<std::pair<std::string, double>> sensors;
  std::unordered_map<std::string, double> lookup;
};

std::string priority_to_string(Priority p) {
  switch (p) {
  case Priority::HIGH:
    return "HIGH";
  case Priority::MEDIUM:
    return "MEDIUM";
  case Priority::LOW:
    return "LOW";
  }
  return "MEDIUM";
}

std::vector<TimestampGroup>
group_by_timestamp(const data::MeasurementBatch &batch) {
  std::vector<TimestampGroup> groups;
  std::unordered_map<std::string, size_t> index;

  for (size_t i = 0; i < batch.size(); ++i) {
    const auto &ts = batch.timestamps()[i];
    const auto &sid = batch.sensor_ids()[i];
    const double v = batch.values()[i];

    auto [it, inserted] = index.emplace(ts, groups.size());
    if (inserted) {
      groups.push_back({ts, {}, {}});
    }

    auto &g = groups[it->second];
    if (!g.lookup.contains(sid)) {
      g.sensors.emplace_back(sid, v);
      g.lookup[sid] = v;
    }
  }
  return groups;
}

// Evaluate a correlation rule using the indexed per-rule result vector.
// Pointer equality matches parent rules to their position in all_rules.
EvaluationResult
evaluate_correlation(const rules::CorrelationRule &corr,
                     const std::vector<std::shared_ptr<rules::Rule>> &all_rules,
                     std::span<const EvaluationResult> per_rule) {
  if (corr.logic() == "AND") {
    for (const auto &parent : corr.parent_rules()) {
      for (size_t i = 0; i < all_rules.size(); ++i) {
        if (all_rules[i].get() != parent.get()) {
          continue;
        }
        if (per_rule[i] != EvaluationResult::ANOMALY) {
          return EvaluationResult::NOMINAL;
        }
        break;
      }
    }
    return EvaluationResult::ANOMALY;
  }
  // OR
  for (const auto &parent : corr.parent_rules()) {
    for (size_t i = 0; i < all_rules.size(); ++i) {
      if (all_rules[i].get() != parent.get()) {
        continue;
      }
      if (per_rule[i] == EvaluationResult::ANOMALY) {
        return EvaluationResult::ANOMALY;
      }
      break;
    }
  }
  return EvaluationResult::NOMINAL;
}

data::TimestampAnomalyRecord
make_anomaly_record(const std::shared_ptr<rules::Rule> &rule,
                    const TimestampGroup &group,
                    const std::vector<std::shared_ptr<rules::Rule>> &all_rules,
                    std::span<const EvaluationResult> per_rule) {
  data::TimestampAnomalyRecord rec;
  rec.timestamp = group.timestamp;
  rec.rule_id = rule->id();
  rec.priority =
      rule->priority() ? priority_to_string(*rule->priority()) : "MEDIUM";

  if (rule->type() == RuleType::CORRELATION) {
    const auto &corr = static_cast<const rules::CorrelationRule &>(*rule);
    for (const auto &parent : corr.parent_rules()) {
      for (size_t i = 0; i < all_rules.size(); ++i) {
        if (all_rules[i].get() != parent.get()) {
          continue;
        }
        if (per_rule[i] == EvaluationResult::ANOMALY) {
          const std::string &sid = parent->sensor_id();
          if (!sid.empty()) {
            if (auto it = group.lookup.find(sid); it != group.lookup.end()) {
              rec.sensor_ids.push_back(sid);
              rec.values.push_back(it->second);
            }
          }
        }
        break;
      }
    }
    return rec;
  }

  const std::string &sid = rule->sensor_id();
  if (auto it = group.lookup.find(sid); it != group.lookup.end()) {
    rec.sensor_ids.push_back(sid);
    rec.values.push_back(it->second);
  }
  return rec;
}

// Turn the per-rule results of one timestamp group into its outcome record.
data::TimestampEvaluationOutcome
build_outcome(const TimestampGroup &group,
              const std::vector<std::shared_ptr<rules::Rule>> &rules,
              std::span<const EvaluationResult> per_rule) {
  data::TimestampEvaluationOutcome outcome;
  outcome.timestamp = group.timestamp;
  outcome.sensors = group.sensors;
  for (size_t i = 0; i < rules.size(); ++i) {
    if (per_rule[i] == EvaluationResult::ANOMALY) {
      outcome.anomalies.push_back(
          make_anomaly_record(rules[i], group, rules, per_rule));
    }
  }

  std::unordered_set<std::string> violating_sensors;
  for (const auto &alarm : outcome.anomalies) {
    for (const auto &sid : alarm.sensor_ids) {
      violating_sensors.insert(sid);
    }
  }
  for (const auto &[sid, value] : group.sensors) {
    if (!violating_sensors.contains(sid)) {
      outcome.nominal_sensors.emplace_back(sid, value);
    }
  }
  return outcome;
}

// Evaluate all rules against one timestamp group using a pre-partitioned index.
// Used by the streaming (sequential) path only; the batch path has its own
// three-phase implementation in evaluate_parallel.
//
// Two-phase design:
//   Phase 1 — leaf rules: each rule operates on a single, distinct sensor_id.
//   Phase 2 — correlation rules: read from Phase-1 results; must be sequential.
data::TimestampEvaluationOutcome
evaluate_timestamp(const TimestampGroup &group,
                   const std::vector<std::shared_ptr<rules::Rule>> &rules,
                   const std::vector<size_t> &leaf_indices,
                   const std::vector<size_t> &corr_indices) {
  // Per-rule results indexed by position in `rules`.
  std::vector<EvaluationResult> per_rule(rules.size(),
                                         EvaluationResult::NOMINAL);

  // Phase 1: leaf rules — independent, each accesses a distinct rule object
  // and writes a distinct slot in per_rule. Deliberately not parallelized:
  // this is the streaming (sequential) path, called once per timestamp, and a
  // parallel region here costs far more than evaluating a handful of rules
  // (measured: 16x slowdown of astralog-seq on the large dataset).
  for (size_t i = 0; i < leaf_indices.size(); ++i) {
    const size_t idx = leaf_indices[i];
    const auto &rule = rules[idx];
    const std::string &sid = rule->sensor_id();
    if (auto it = group.lookup.find(sid); it != group.lookup.end()) {
      per_rule[idx] = rule->evaluate(sid, it->second);
    }
  }

  // Phase 2: correlation rules depend on Phase-1 results; sequential.
  for (const size_t idx : corr_indices) {
    const auto &corr = static_cast<const rules::CorrelationRule &>(*rules[idx]);
    per_rule[idx] = evaluate_correlation(corr, rules, per_rule);
  }

  return build_outcome(group, rules, per_rule);
}

} // namespace

// ── JsonValidatorFilter ──────────────────────────────────────────────────────

std::optional<data::Measurement> JsonValidatorFilter::validate(
    const std::string &json_str,
    const sensors::SensorConfig *sensor_config) const {
  try {
    auto m = data::Measurement::from_json(json::parse(json_str));
    if (!m) {
      return std::nullopt;
    }
    // sensor_id must be listed in the manifest when one is loaded.
    if (sensor_config && !sensor_config->empty() &&
        !sensor_config->contains(m->sensor_id)) {
      return std::nullopt;
    }
    return m;
  } catch (...) {
    return std::nullopt;
  }
}

data::MeasurementBatch JsonValidatorFilter::validate_batch(
    const std::vector<std::string> &json_strings,
    const sensors::SensorConfig *sensor_config) const {
  const size_t n = json_strings.size();

  // JSON parsing dominates the cost and every packet is independent, so
  // validate in parallel and assemble the batch sequentially afterwards to
  // keep the original packet order.
  std::vector<std::optional<data::Measurement>> parsed(n);
#pragma omp parallel for
  for (size_t i = 0; i < n; ++i) {
    parsed[i] = validate(json_strings[i], sensor_config);
  }

  data::MeasurementBatch batch(n);
  for (auto &m : parsed) {
    if (m) {
      batch.add(*m);
    }
  }
  return batch;
}

// ── BatchPipe ────────────────────────────────────────────────────────────────

bool BatchPipe::try_add(const data::Measurement &m) {
  if (!current_timestamp_.empty() && m.timestamp != current_timestamp_) {
    return false; // timestamp boundary — caller must flush() first
  }
  current_timestamp_ = m.timestamp;
  pending_.add(m);
  return true;
}

data::MeasurementBatch BatchPipe::flush() {
  data::MeasurementBatch result;
  std::swap(result, pending_);
  current_timestamp_.clear();
  return result;
}

// ── RuleEvaluationFilter ─────────────────────────────────────────────────────

RuleEvaluationFilter::RuleEvaluationFilter() = default;

void RuleEvaluationFilter::add_rule(std::shared_ptr<rules::Rule> rule) {
  rules_.push_back(std::move(rule));
  rebuild_indices();
}

void RuleEvaluationFilter::rebuild_indices() {
  // Stable sort: leaf rules ordered by priority (HIGH first), correlation last.
  std::stable_sort(rules_.begin(), rules_.end(),
                   [](const auto &a, const auto &b) {
                     const bool a_corr = (a->type() == RuleType::CORRELATION);
                     const bool b_corr = (b->type() == RuleType::CORRELATION);
                     if (a_corr != b_corr) {
                       return !a_corr; // leaf before correlation
                     }
                     if (!a_corr && a->priority() && b->priority()) {
                       return *a->priority() < *b->priority();
                     }
                     return false;
                   });

  leaf_indices_.clear();
  corr_indices_.clear();
  stateless_leaf_indices_.clear();
  stateful_leaf_indices_.clear();
  for (size_t i = 0; i < rules_.size(); ++i) {
    switch (rules_[i]->type()) {
    case RuleType::CORRELATION:
      corr_indices_.push_back(i);
      break;
    case RuleType::SIMPLE:
      leaf_indices_.push_back(i);
      stateless_leaf_indices_.push_back(i);
      break;
    default: // STEP_DIFFERENCE, STATEFUL: carry state across timestamps
      leaf_indices_.push_back(i);
      stateful_leaf_indices_.push_back(i);
      break;
    }
  }
}

std::vector<data::TimestampEvaluationOutcome>
RuleEvaluationFilter::evaluate_sequential(
    const data::MeasurementBatch &batch,
    const std::unordered_set<std::string> *dispatched_timestamps) {
  std::vector<data::TimestampEvaluationOutcome> outcomes;
  for (const auto &group : group_by_timestamp(batch)) {
    if (dispatched_timestamps &&
        dispatched_timestamps->contains(group.timestamp)) {
      continue;
    }
    outcomes.push_back(
        evaluate_timestamp(group, rules_, leaf_indices_, corr_indices_));
  }
  return outcomes;
}

std::vector<data::TimestampEvaluationOutcome>
RuleEvaluationFilter::evaluate_parallel(
    const data::MeasurementBatch &batch,
    const std::unordered_set<std::string> *dispatched_timestamps) {
  std::vector<TimestampGroup> groups;
  for (auto &group : group_by_timestamp(batch)) {
    if (dispatched_timestamps &&
        dispatched_timestamps->contains(group.timestamp)) {
      continue;
    }
    groups.push_back(std::move(group));
  }

  const size_t n_groups = groups.size();
  const size_t n_rules = rules_.size();
  std::vector<data::TimestampEvaluationOutcome> outcomes(n_groups);

  // Per-group, per-rule result matrix; row g spans
  // [g * n_rules, (g + 1) * n_rules).
  std::vector<EvaluationResult> per_rule(n_groups * n_rules,
                                         EvaluationResult::NOMINAL);
  const auto row = [&](size_t g) {
    return std::span<EvaluationResult>(per_rule).subspan(g * n_rules, n_rules);
  };

  // Phase 1: stateless leaf rules — evaluate() has no side effects, so groups
  // can be processed concurrently and in any order.
#pragma omp parallel for schedule(static)
  for (size_t g = 0; g < n_groups; ++g) {
    auto results = row(g);
    for (const size_t idx : stateless_leaf_indices_) {
      const auto &rule = rules_[idx];
      const std::string &sid = rule->sensor_id();
      if (auto it = groups[g].lookup.find(sid); it != groups[g].lookup.end()) {
        results[idx] = rule->evaluate(sid, it->second);
      }
    }
  }

  // Phase 2: stateful leaf rules carry state from one timestamp to the next
  // (previous value / consecutive count), so groups must stay in input order.
  for (size_t g = 0; g < n_groups; ++g) {
    auto results = row(g);
    for (const size_t idx : stateful_leaf_indices_) {
      const auto &rule = rules_[idx];
      const std::string &sid = rule->sensor_id();
      if (auto it = groups[g].lookup.find(sid); it != groups[g].lookup.end()) {
        results[idx] = rule->evaluate(sid, it->second);
      }
    }
  }

  // Phase 3: correlation rules read only their own group's Phase-1/2 results,
  // and each outcome is built from a single group — parallel across groups.
#pragma omp parallel for schedule(static)
  for (size_t g = 0; g < n_groups; ++g) {
    auto results = row(g);
    for (const size_t idx : corr_indices_) {
      const auto &corr =
          static_cast<const rules::CorrelationRule &>(*rules_[idx]);
      results[idx] = evaluate_correlation(corr, rules_, results);
    }
    outcomes[g] = build_outcome(groups[g], rules_, results);
  }

  return outcomes;
}

// ── Pipeline (shared) ────────────────────────────────────────────────────────

void Pipeline::initialize(const std::string &sensors_config,
                          const std::string &rules_config,
                          const std::string &output_csv,
                          const std::string &output_log) {
  if (!sensors_config.empty()) {
    sensor_config_.load(sensors_config);
  }
  csv_sink_ = std::make_unique<log::CsvSink>(output_csv);
  log_sink_ = std::make_unique<log::LogSink>(output_log);
}

// ── SequentialPipeline ───────────────────────────────────────────────────────

void SequentialPipeline::process_packet(const std::string &json_str) {
  auto m = validator_.validate(json_str, active_sensor_config());
  if (!m) {
    return;
  }

  if (!batch_pipe_.try_add(*m)) {
    // Timestamp changed: evaluate the completed batch, then start a new one.
    evaluate_and_dispatch(batch_pipe_.flush());
    batch_pipe_.try_add(*m); // always succeeds on a fresh batch
  }
}

void SequentialPipeline::process_batch(
    const std::vector<std::string> &json_strings) {
  for (const auto &s : json_strings) {
    process_packet(s);
  }
}

void SequentialPipeline::flush() {
  if (batch_pipe_.has_pending()) {
    evaluate_and_dispatch(batch_pipe_.flush());
  }
  flush_sinks();
}

void SequentialPipeline::evaluate_and_dispatch(data::MeasurementBatch batch) {
  if (batch.empty()) {
    return;
  }
  auto outcomes =
      rule_evaluator_.evaluate_sequential(batch, &dispatched_timestamps_);
  dispatch_outcomes(outcomes);
}

// ── ParallelPipeline ─────────────────────────────────────────────────────────

void ParallelPipeline::process_packet(const std::string &json_str) {
  buffered_.push_back(json_str);
}

void ParallelPipeline::process_batch(
    const std::vector<std::string> &json_strings) {
  auto batch = validator_.validate_batch(json_strings, active_sensor_config());
  if (batch.empty()) {
    return;
  }
  auto outcomes =
      rule_evaluator_.evaluate_parallel(batch, &dispatched_timestamps_);
  dispatch_outcomes(outcomes);
}

void ParallelPipeline::flush() {
  if (!buffered_.empty()) {
    process_batch(buffered_);
    buffered_.clear();
  }
  flush_sinks();
}

} // namespace astralog::pipeline
