#pragma once

#include <string>

namespace astralog {
namespace config {

const std::string DEFAULT_OUTPUT_VALID = "valid_data.csv";
const std::string DEFAULT_OUTPUT_ANOMALIES = "alarms.log";

} // namespace config

/// Priority levels for rules, ordered so that lower numeric value = higher
/// urgency.
enum class Priority {
  HIGH = 0,   ///<
  MEDIUM = 1, ///<
  LOW = 2,    ///<
};

/// Discriminator for the four rule archetypes parsed from rules.json.
enum class RuleType {
  SIMPLE,          ///< Threshold-based on a single measurement.
  STEP_DIFFERENCE, ///< Compare current vs previous measurement.
  STATEFUL,        ///< Fire after N consecutive threshold breaches.
  CORRELATION      ///< Logical AND/OR of parent leaf rules.
};

/// Result returned by Rule::evaluate().
enum class EvaluationResult {
  NOMINAL = 0, ///<
  ANOMALY = 1  ///<
};

} // namespace astralog
