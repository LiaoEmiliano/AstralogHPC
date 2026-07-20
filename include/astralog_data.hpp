#pragma once

#include "astralog_config.hpp"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace astralog::data {
using json = nlohmann::json;

/// One validated JSON packet emitted by a sensor.
struct Measurement {
  std::string timestamp; ///< ISO 8601 datetime string (YYYY-MM-DDTHH:MM:SS).
  std::string sensor_id; ///< Identifier matching the sensor manifest.
  double value;          ///< Numeric reading.
  std::string priority;  ///< "HIGH", "MEDIUM", or "LOW".

  /// Deserializes a JSON object; returns nullopt if any field is missing, the
  /// wrong type, or fails is_valid().
  static std::optional<Measurement> from_json(const json &json);

  /// Returns false when timestamp is not ISO 8601 (YYYY-MM-DDTHH:MM:SS) or
  /// priority is not HIGH / MEDIUM / LOW.
  bool is_valid() const;
};

/// Validated measurements stored column-oriented (SoA) for cache-friendly
/// iteration in rule evaluation and OpenMP loops.
class MeasurementBatch {
public:
  MeasurementBatch() = default;
  /// Pre-allocates column vectors for @p capacity measurements.
  explicit MeasurementBatch(size_t capacity);

  /// Appends @p m to all three column vectors.
  void add(const Measurement &m);
  /// Resets all columns; used in tests and by BatchPipe::flush().
  void clear();

  size_t size() const { return count_; }
  bool empty() const { return count_ == 0; }
  /// True when count_ has reached the capacity hint given at construction.
  /// @note Not checked by the pipeline — only exercised in unit tests.
  bool is_full() const { return count_ >= capacity_; }

  /// @name Column accessors for parallel/SIMD processing.
  /// @{
  std::vector<double> &values() { return values_; }
  const std::vector<double> &values() const { return values_; }
  std::vector<std::string> &sensor_ids() { return sensor_ids_; }
  const std::vector<std::string> &sensor_ids() const { return sensor_ids_; }
  std::vector<std::string> &timestamps() { return timestamps_; }
  const std::vector<std::string> &timestamps() const { return timestamps_; }
  /// @}

private:
  std::vector<double> values_;
  std::vector<std::string> sensor_ids_;
  std::vector<std::string> timestamps_;
  size_t count_ = 0;
  size_t capacity_ = 0;
};

/// One triggered rule record for a single timestamp group.
struct TimestampAnomalyRecord {
  std::string timestamp; ///<
  std::string rule_id;   ///<
  std::string priority;  ///< "HIGH", "MEDIUM", or "LOW".
  std::vector<std::string>
      sensor_ids;             ///< Sensors that contributed to the alarm.
  std::vector<double> values; ///< Corresponding readings.
};

/// Aggregated result for all sensors at one timestamp: full sensor list,
/// sensors that did not trigger any rule, and any anomaly records.
struct TimestampEvaluationOutcome {
  std::string timestamp; ///<
  std::vector<std::pair<std::string, double>>
      sensors; ///< All sensors seen at this timestamp.
  /// Sensors at this timestamp that did not appear in any triggered rule.
  std::vector<std::pair<std::string, double>> nominal_sensors;
  std::vector<TimestampAnomalyRecord> anomalies; ///<
};

} // namespace astralog::data
