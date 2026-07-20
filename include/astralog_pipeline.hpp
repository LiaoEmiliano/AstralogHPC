#pragma once

#include "astralog_config.hpp"
#include "astralog_data.hpp"
#include "astralog_io.hpp"
#include "astralog_rules.hpp"
#include "astralog_sensors.hpp"
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace astralog::pipeline {

/// Validates and parses incoming JSON packets.
/// Checks: JSON well-formedness, mandatory fields, numeric value, ISO 8601
/// timestamp, priority ∈ {HIGH,MEDIUM,LOW}, and (when sensor_config is
/// provided) sensor_id ∈ known sensors.
class JsonValidatorFilter {
public:
  /// Parses and validates a single JSON string.
  /// @param sensor_config Optional manifest; pass nullptr to accept any
  /// sensor_id.
  /// @return nullopt on any error (malformed JSON, bad field, unknown sensor).
  std::optional<data::Measurement>
  validate(const std::string &json_str,
           const sensors::SensorConfig *sensor_config = nullptr) const;

  /// Validates a batch of JSON strings in parallel (OpenMP), then assembles
  /// the valid measurements into a MeasurementBatch in input order.
  /// @param sensor_config Optional manifest; pass nullptr to accept any
  /// sensor_id.
  data::MeasurementBatch
  validate_batch(const std::vector<std::string> &json_strings,
                 const sensors::SensorConfig *sensor_config = nullptr) const;
};

/// Accumulates measurements that share the same timestamp into a single batch.
/// Used by SequentialPipeline to group streaming packets before rule
/// evaluation.
class BatchPipe {
public:
  BatchPipe() = default;

  /// Adds @p m to the pending batch.
  /// @return false (without adding) when @p m has a different timestamp than
  /// the
  ///         current batch — caller must flush() first, then try again.
  bool try_add(const data::Measurement &m);

  /// Returns the accumulated batch and resets internal state.
  data::MeasurementBatch flush();

  bool has_pending() const { return !pending_.empty(); }
  const std::string &current_timestamp() const { return current_timestamp_; }

private:
  data::MeasurementBatch pending_;
  std::string current_timestamp_;
};

/// Evaluates rules against a MeasurementBatch grouped by timestamp.
///
/// Rules are partitioned at add_rule() time into:
///   - leaf_indices_  — non-correlation rules; independent per timestamp group.
///   - corr_indices_  — correlation rules; depend on leaf results.
///
/// Within leaf rules, statefulness determines parallelism safety:
///   - stateless (SIMPLE) — parallel-safe across timestamp groups.
///   - stateful (STEP_DIFFERENCE, STATEFUL) — must run sequentially in input
///   order.
class RuleEvaluationFilter {
public:
  RuleEvaluationFilter();

  /// Appends @p rule and rebuilds the sorted index lists.
  void add_rule(std::shared_ptr<rules::Rule> rule);

  /// Evaluates every timestamp group in @p batch sequentially
  /// (single-threaded). Input is already validated: only known sensors with
  /// correct fields reach here.
  /// @param dispatched_timestamps Timestamps to skip (already written to
  /// output).
  std::vector<data::TimestampEvaluationOutcome> evaluate_sequential(
      const data::MeasurementBatch &batch,
      const std::unordered_set<std::string> *dispatched_timestamps = nullptr);

  /// OpenMP variant of evaluate_sequential with identical results. Three
  /// phases:
  ///   1. Stateless leaf rules  — parallel across timestamp groups.
  ///   2. Stateful leaf rules   — sequential in input order (carry state).
  ///   3. Correlation rules + outcome building — parallel across groups.
  /// @param dispatched_timestamps Timestamps to skip (already written to
  /// output).
  std::vector<data::TimestampEvaluationOutcome> evaluate_parallel(
      const data::MeasurementBatch &batch,
      const std::unordered_set<std::string> *dispatched_timestamps = nullptr);

  /// Read-only access to the sorted rule list (used in tests and
  /// make_anomaly_record).
  const std::vector<std::shared_ptr<rules::Rule>> &rules() const {
    return rules_;
  }

private:
  std::vector<std::shared_ptr<rules::Rule>> rules_;
  std::vector<size_t> leaf_indices_; ///< Positions of non-correlation rules.
  std::vector<size_t> corr_indices_; ///< Positions of correlation rules.
  std::vector<size_t>
      stateless_leaf_indices_; ///< SIMPLE rules — parallel-safe.
  std::vector<size_t>
      stateful_leaf_indices_; ///< STEP_DIFFERENCE / STATEFUL — sequential.

  /// Stable-sorts rules_ (leaf by priority HIGH→LOW, correlation last) and
  /// rebuilds all four index lists. Called after every add_rule().
  void rebuild_indices();
};

/// Shared backbone of both pipeline variants: configuration, validation, rule
/// evaluation, output sinks, and once-per-timestamp dispatch. Subclasses only
/// decide how packets are fed through and which evaluator variant runs.
class Pipeline {
public:
  Pipeline() = default;
  virtual ~Pipeline() = default;

  /// Loads the sensor manifest and rules config, then creates both output
  /// sinks.
  /// @param sensors_config Path to the YAML sensor manifest (empty = no
  /// filtering).
  /// @param rules_config   Path to rules.json (ignored here; already loaded via
  ///                       SystemInitializer).
  /// @param output_csv     Destination CSV for nominal readings.
  /// @param output_log     Destination log for anomaly records.
  void
  initialize(const std::string &sensors_config, const std::string &rules_config,
             const std::string &output_csv = config::DEFAULT_OUTPUT_VALID,
             const std::string &output_log = config::DEFAULT_OUTPUT_ANOMALIES);

  /// Feed a single JSON or CSV-converted packet.
  virtual void process_packet(const std::string &json_str) = 0;

  /// Feed many packets at once.
  virtual void process_batch(const std::vector<std::string> &json_strings) = 0;

  /// Evaluate anything still pending and write both sinks to disk.
  virtual void flush() = 0;

  /// Registers @p rule with the rule evaluator.
  void add_rule(std::shared_ptr<rules::Rule> rule) {
    rule_evaluator_.add_rule(std::move(rule));
  }

  /// Sensor metadata parsed from the YAML manifest (empty if none loaded).
  const sensors::SensorConfig &sensor_config() const { return sensor_config_; }

protected:
  JsonValidatorFilter validator_;
  RuleEvaluationFilter rule_evaluator_;
  sensors::SensorConfig sensor_config_;
  std::unique_ptr<log::CsvSink> csv_sink_;
  std::unique_ptr<log::LogSink> log_sink_;
  /// Tracks timestamps already written so re-evaluation doesn't double-emit.
  std::unordered_set<std::string> dispatched_timestamps_;

  /// @return nullptr when no manifest is loaded (validator accepts any sensor).
  const sensors::SensorConfig *active_sensor_config() const {
    return sensor_config_.empty() ? nullptr : &sensor_config_;
  }

  /// Calls flush() on both sinks, draining their in-memory buffers to disk.
  void flush_sinks() {
    csv_sink_->flush();
    log_sink_->flush();
  }

  /// Routes each outcome to the appropriate sink, skipping already-dispatched
  /// timestamps. Nominal sensors → csv_sink_; anomalies → log_sink_.
  void dispatch_outcomes(
      const std::vector<data::TimestampEvaluationOutcome> &outcomes) {
    for (const auto &outcome : outcomes) {
      if (dispatched_timestamps_.contains(outcome.timestamp)) {
        continue;
      }
      for (const auto &alarm : outcome.anomalies) {
        if (alarm.sensor_ids.empty()) {
          continue;
        }
        log_sink_->write_anomaly(alarm);
      }
      if (!outcome.nominal_sensors.empty()) {
        data::TimestampEvaluationOutcome nominal;
        nominal.timestamp = outcome.timestamp;
        nominal.sensors = outcome.nominal_sensors;
        csv_sink_->write_nominal(nominal);
      }
      dispatched_timestamps_.insert(outcome.timestamp);
    }
  }
};

/// Streaming variant: packets are validated one by one and grouped on the fly;
/// each completed timestamp batch is evaluated with evaluate_sequential().
/// Memory use is constant in the input size, matching on-line operation.
class SequentialPipeline : public Pipeline {
public:
  /// Validates the packet, groups it with pending measurements, and evaluates
  /// the completed batch whenever the timestamp changes.
  void process_packet(const std::string &json_str) override;

  /// Calls process_packet() in a loop; exists so SequentialPipeline satisfies
  /// the Pipeline interface without a separate bulk path.
  void process_batch(const std::vector<std::string> &json_strings) override;

  /// Evaluates any pending batch, then flushes both output sinks to disk.
  void flush() override;

private:
  BatchPipe batch_pipe_;

  /// Runs rule evaluation on @p batch and forwards outcomes to
  /// dispatch_outcomes().
  void evaluate_and_dispatch(data::MeasurementBatch batch);
};

/// Batch variant (OpenMP): packets are validated in a parallel loop and all
/// timestamp groups are evaluated with evaluate_parallel(). process_packet()
/// only buffers; evaluation happens in process_batch() or at flush(). Produces
/// the same outputs as the sequential variant, line for line.
class ParallelPipeline : public Pipeline {
public:
  /// Buffers the raw JSON string; does not validate or evaluate immediately.
  void process_packet(const std::string &json_str) override;

  /// Validates @p json_strings in parallel, then evaluates all timestamp groups
  /// via evaluate_parallel(). Called by main_omp.cpp with the full input.
  void process_batch(const std::vector<std::string> &json_strings) override;

  /// Processes any buffered packets (from process_packet() calls), then flushes
  /// both output sinks to disk.
  void flush() override;

private:
  std::vector<std::string> buffered_; ///< Packets queued by process_packet().
};

} // namespace astralog::pipeline
