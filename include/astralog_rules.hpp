#pragma once

#include "astralog_config.hpp"
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace astralog::rules {
using json = nlohmann::json;

/// Abstract rule. Leaf rules (simple / step_difference / stateful) are
/// evaluated per sensor reading. Correlation rules combine leaf results.
class Rule {
public:
  virtual ~Rule() = default;

  virtual std::string id() const = 0;
  virtual RuleType type() const = 0;
  virtual std::optional<Priority> priority() const = 0;
  /// @return The sensor_id this rule targets; empty string for correlation
  /// rules.
  virtual std::string sensor_id() const = 0;

  /// Factory: parses one rule object from rules.json. Correlation rules resolve
  /// their parent ids against @p rules accumulated so far.
  /// @return nullptr on any validation error (unknown type, missing fields,
  ///         unresolved parent id).
  static std::shared_ptr<Rule>
  from_json(const json &json, std::vector<std::shared_ptr<Rule>> &rules);

  /// Evaluates one (sensor_id, value) measurement.
  /// Returns NOMINAL when sensor_id doesn't match this rule's target.
  /// For stateful rules, mutates internal state (prev value / count).
  virtual EvaluationResult evaluate(const std::string &sensor_id,
                                    double value) = 0;
};

/// Fires when sensor's value op threshold (op is '>' or '<').
class SimpleRule : public Rule {
private:
  std::string id_;
  double threshold_;
  std::optional<Priority> priority_;
  std::string sensor_id_;
  char op_;

public:
  SimpleRule(const std::string &id, double threshold,
             std::optional<Priority> priority, const std::string &sensor_id,
             char op);
  std::string id() const override;
  RuleType type() const override;
  std::optional<Priority> priority() const override;
  std::string sensor_id() const override;
  /// Stateless: `value op threshold_` → ANOMALY, else NOMINAL.
  EvaluationResult evaluate(const std::string &sensor_id,
                            double value) override;
};

/// Fires when the step between consecutive readings exceeds threshold.
/// op '>' detects upward spikes; '<' detects downward drops.
///
/// @note Stateful: holds prev_value across evaluate() calls — not safe for
///       parallel evaluation across timestamps.
class StepDifferenceRule : public Rule {
private:
  std::string id_;
  double threshold_;
  std::optional<Priority> priority_;
  std::string sensor_id_;
  char op_; ///< '>' or '<'
  double prev_value = 0.0;
  bool has_prev_value = false;

public:
  StepDifferenceRule(const std::string &id, double threshold,
                     std::optional<Priority> priority,
                     const std::string &sensor_id, char op);
  std::string id() const override;
  RuleType type() const override;
  std::optional<Priority> priority() const override;
  std::string sensor_id() const override;
  /// Returns NOMINAL on the first call (no prev). Updates prev_value each call.
  EvaluationResult evaluate(const std::string &sensor_id,
                            double value) override;
};

/// Fires when a sensor reads op threshold for consecutive_measurements_ times
/// in a row; resets the counter on any non-triggering reading.
///
/// @note Stateful: holds count across evaluate() calls — not safe for parallel
///       evaluation across timestamps.
class StatefulRule : public Rule {
private:
  std::string id_;
  double threshold_;
  std::optional<Priority> priority_;
  std::string sensor_id_;
  char op_;
  int consecutive_measurements_;
  int count = 0;

public:
  StatefulRule(const std::string &id, double threshold,
               std::optional<Priority> priority, const std::string &sensor_id,
               char op, int consecutive_measurements);
  std::string id() const override;
  RuleType type() const override;
  std::optional<Priority> priority() const override;
  std::string sensor_id() const override;
  /// Increments count when condition holds, resets to 0 otherwise.
  /// Fires ANOMALY only when count reaches consecutive_measurements_.
  EvaluationResult evaluate(const std::string &sensor_id,
                            double value) override;
};

/// Fires when the AND/OR combination of its parent leaf rules fires.
///
/// The pipeline evaluates correlation rules via the evaluate_correlation()
/// helper in astralog_pipeline.cpp rather than calling evaluate() directly —
/// see that method's documentation for why.
class CorrelationRule : public Rule {
private:
  std::string id_;
  std::optional<Priority> priority_;
  std::string logic_;
  std::vector<std::shared_ptr<Rule>> parent_rules_;

public:
  CorrelationRule(const std::string &id, std::optional<Priority> priority,
                  const std::string &logic,
                  const std::vector<std::shared_ptr<Rule>> &parent_rules);
  std::string id() const override;
  RuleType type() const override;
  std::optional<Priority> priority() const override;
  /// Always returns "" — correlation rules span multiple sensors.
  std::string sensor_id() const override;

  /// NOT USED — do not call this method. Always returns NOMINAL.
  ///
  /// This signature receives only one (sensor_id, value) pair, so every parent
  /// rule targeting a different sensor would return NOMINAL, making the
  /// correlation impossible to fire correctly. Calling it on stateful parents
  /// would also corrupt their internal state by advancing it twice per
  /// timestamp.
  ///
  /// Use evaluate_correlation() in astralog_pipeline.cpp instead, which reads
  /// from the per-rule result vector built in Phase 1.
  EvaluationResult evaluate(const std::string &sensor_id,
                            double value) override;

  /// Parent leaf rules whose results are combined by logic_.
  const std::vector<std::shared_ptr<Rule>> &parent_rules() const {
    return parent_rules_;
  }
  /// "AND" or "OR".
  const std::string &logic() const { return logic_; }
};

} // namespace astralog::rules
