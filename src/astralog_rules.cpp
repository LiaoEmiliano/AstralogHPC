#include "astralog_rules.hpp"

#include <optional>
#include <string>
#include <vector>

namespace astralog::rules {

std::string Rule::sensor_id() const { return ""; }

namespace {

std::optional<Priority> parse_priority(const json &j) {
  if (!j.contains("priority") || !j["priority"].is_string()) {
    return std::nullopt;
  }
  const std::string priority = j["priority"].get<std::string>();
  if (priority == "LOW") {
    return Priority::LOW;
  }
  if (priority == "MEDIUM") {
    return Priority::MEDIUM;
  }
  if (priority == "HIGH") {
    return Priority::HIGH;
  }
  return std::nullopt;
}

std::optional<RuleType> parse_type(const json &j) {
  if (!j.contains("type") || !j["type"].is_string()) {
    return std::nullopt;
  }
  const std::string type = j["type"].get<std::string>();
  if (type == "simple") {
    return RuleType::SIMPLE;
  }
  if (type == "step_difference") {
    return RuleType::STEP_DIFFERENCE;
  }
  if (type == "stateful") {
    return RuleType::STATEFUL;
  }
  if (type == "correlation") {
    return RuleType::CORRELATION;
  }
  return std::nullopt;
}

} // namespace

// Parse a single rule object from the rules.json schema, e.g.:
//   {"rule_id":"R002","type":"simple","sensor_id":"TEMP-012",
//    "operator":">","value":94.25,"priority":"HIGH"}
// Correlation rules carry "logic" + "conditions" (ids of previously declared
// rules) instead of sensor_id/operator/value, so those are resolved against the
// rules accumulated so far.
std::shared_ptr<Rule>
Rule::from_json(const json &json, std::vector<std::shared_ptr<Rule>> &rules) {
  // Mandatory id, must look like "R..." per the ESA convention.
  if (!json.contains("rule_id") || !json["rule_id"].is_string()) {
    return nullptr;
  }
  const std::string id = json["rule_id"].get<std::string>();
  if (id.empty() || id[0] != 'R') {
    return nullptr;
  }

  const std::optional<Priority> priority = parse_priority(json);
  if (!priority.has_value()) {
    return nullptr;
  }

  const std::optional<RuleType> type = parse_type(json);
  if (!type.has_value()) {
    return nullptr;
  }

  if (*type == RuleType::CORRELATION) {
    if (!json.contains("logic") || !json["logic"].is_string()) {
      return nullptr;
    }
    const std::string logic = json["logic"].get<std::string>();
    if (logic != "AND" && logic != "OR") {
      return nullptr;
    }
    if (!json.contains("conditions") || !json["conditions"].is_array() ||
        json["conditions"].size() < 2) {
      return nullptr;
    }
    const auto conditions = json["conditions"].get<std::vector<std::string>>();

    std::vector<std::shared_ptr<Rule>> parent_rules;
    for (const auto &condition : conditions) {
      bool resolved = false;
      for (const auto &existing : rules) {
        if (existing->id() == condition) {
          parent_rules.push_back(existing);
          resolved = true;
          break;
        }
      }
      if (!resolved) {
        // A correlation rule that references an unknown rule is unusable.
        return nullptr;
      }
    }
    return std::make_shared<CorrelationRule>(id, priority, logic, parent_rules);
  }

  // Threshold-based rules (simple / step_difference / stateful).
  if (!json.contains("sensor_id") || !json["sensor_id"].is_string()) {
    return nullptr;
  }
  const std::string sensor_id = json["sensor_id"].get<std::string>();

  if (!json.contains("value") || !json["value"].is_number()) {
    return nullptr;
  }
  const double threshold = json["value"].get<double>();

  if (!json.contains("operator") || !json["operator"].is_string()) {
    return nullptr;
  }
  const std::string op_str = json["operator"].get<std::string>();
  if (op_str != ">" && op_str != "<") {
    return nullptr;
  }
  const char op = op_str[0];

  switch (*type) {
  case RuleType::SIMPLE:
    return std::make_shared<SimpleRule>(id, threshold, priority, sensor_id, op);
  case RuleType::STEP_DIFFERENCE:
    return std::make_shared<StepDifferenceRule>(id, threshold, priority,
                                                sensor_id, op);
  case RuleType::STATEFUL: {
    if (!json.contains("consecutive_measurements") ||
        !json["consecutive_measurements"].is_number_integer()) {
      return nullptr;
    }
    const int consecutive_measurements =
        json["consecutive_measurements"].get<int>();
    return std::make_shared<StatefulRule>(id, threshold, priority, sensor_id,
                                          op, consecutive_measurements);
  }
  default:
    return nullptr;
  }
}

// SimpleRule implementation
SimpleRule::SimpleRule(const std::string &id, double threshold,
                       std::optional<Priority> priority,
                       const std::string &sensor_id, char op) {
  id_ = id;
  threshold_ = threshold;
  priority_ = priority;
  sensor_id_ = sensor_id;
  op_ = op;
}
std::string SimpleRule::id() const { return id_; }
RuleType SimpleRule::type() const { return RuleType::SIMPLE; }
std::optional<Priority> SimpleRule::priority() const { return priority_; }
std::string SimpleRule::sensor_id() const { return sensor_id_; }

EvaluationResult SimpleRule::evaluate(const std::string &sensor_id,
                                      double value) {
  if (sensor_id != sensor_id_) {
    return EvaluationResult::NOMINAL; // not applicable
  }
  if (op_ == '>') {
    return value > threshold_ ? EvaluationResult::ANOMALY
                              : EvaluationResult::NOMINAL;
  }
  return value < threshold_ ? EvaluationResult::ANOMALY
                            : EvaluationResult::NOMINAL;
}

// StepDifferenceRule implementation
StepDifferenceRule::StepDifferenceRule(const std::string &id, double threshold,
                                       std::optional<Priority> priority,
                                       const std::string &sensor_id, char op) {
  id_ = id;
  threshold_ = threshold;
  priority_ = priority;
  sensor_id_ = sensor_id;
  op_ = op;
}
std::string StepDifferenceRule::id() const { return id_; }
RuleType StepDifferenceRule::type() const { return RuleType::STEP_DIFFERENCE; }
std::optional<Priority> StepDifferenceRule::priority() const {
  return priority_;
}
std::string StepDifferenceRule::sensor_id() const { return sensor_id_; }
EvaluationResult StepDifferenceRule::evaluate(const std::string &sensor_id,
                                              double value) {
  if (sensor_id != sensor_id_) {
    return EvaluationResult::NOMINAL;
  }
  if (!has_prev_value) {
    prev_value = value;
    has_prev_value = true;
    return EvaluationResult::NOMINAL; // not enough data to evaluate
  }

  const double prev = prev_value;
  prev_value = value;
  // '>' fires when value jumped UP   by more than threshold_ from prev
  // '<' fires when value dropped DOWN by more than threshold_ from prev
  if (op_ == '>') {
    return value > prev + threshold_ ? EvaluationResult::ANOMALY
                                     : EvaluationResult::NOMINAL;
  }
  return value < prev - threshold_ ? EvaluationResult::ANOMALY
                                   : EvaluationResult::NOMINAL;
}

// StatefulRule implementation
StatefulRule::StatefulRule(const std::string &id, double threshold,
                           std::optional<Priority> priority,
                           const std::string &sensor_id, char op,
                           int consecutive_measurements) {
  id_ = id;
  threshold_ = threshold;
  priority_ = priority;
  sensor_id_ = sensor_id;
  op_ = op;
  consecutive_measurements_ = consecutive_measurements;
}
std::string StatefulRule::id() const { return id_; }
RuleType StatefulRule::type() const { return RuleType::STATEFUL; }
std::optional<Priority> StatefulRule::priority() const { return priority_; }
std::string StatefulRule::sensor_id() const { return sensor_id_; }
EvaluationResult StatefulRule::evaluate(const std::string &sensor_id,
                                        double value) {
  if (sensor_id != sensor_id_) {
    return EvaluationResult::NOMINAL;
  }
  if (op_ == '>') {
    count = value > threshold_ ? count + 1 : 0;
  } else {
    count = value < threshold_ ? count + 1 : 0;
  }
  return count == consecutive_measurements_ ? EvaluationResult::ANOMALY
                                            : EvaluationResult::NOMINAL;
}

// CorrelationRule implementation
CorrelationRule::CorrelationRule(
    const std::string &id, std::optional<Priority> priority,
    const std::string &logic,
    const std::vector<std::shared_ptr<Rule>> &parent_rules) {
  id_ = id;
  priority_ = priority;
  logic_ = logic;
  parent_rules_ = parent_rules;
}
std::string CorrelationRule::id() const { return id_; }
RuleType CorrelationRule::type() const { return RuleType::CORRELATION; }
std::optional<Priority> CorrelationRule::priority() const { return priority_; }
std::string CorrelationRule::sensor_id() const { return ""; }

// NOT USED — do not call this method.
//
// A correlation rule combines results from parent leaf rules that each target
// a DIFFERENT sensor. This signature only receives one (sensor_id, value) pair,
// so every parent rule whose sensor_id doesn't match would return NOMINAL,
// making the correlation impossible to fire correctly.
//
// Additionally, calling evaluate() on stateful parent rules
// (StepDifferenceRule, StatefulRule) would advance their internal state a
// second time, corrupting all future evaluations for that timestamp and beyond.
//
// The pipeline evaluates correlation rules via the evaluate_correlation()
// helper in astralog_pipeline.cpp, which reads from the per-rule result vector
// built in Phase 1 — where each leaf rule was already evaluated against its
// correct sensor. This method exists only to satisfy the Rule interface.
EvaluationResult CorrelationRule::evaluate(const std::string &, double) {
  return EvaluationResult::NOMINAL;
}
} // namespace astralog::rules
