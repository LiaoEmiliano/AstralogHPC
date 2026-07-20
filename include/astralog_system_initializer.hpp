#pragma once

#include "astralog_rules.hpp"
#include "astralog_sensors.hpp"
#include <memory>
#include <string>
#include <vector>

namespace astralog {

/// Static loader used by both mains to parse config files before building a
/// pipeline. Holds the parsed rules and sensor config in static storage so
/// they survive the pipeline's lifetime.
class SystemInitializer {
public:
  /// Parses rules.json into loaded_rules_. Called by both mains before
  /// constructing a pipeline; rules are then pushed via pipeline->add_rule().
  /// @return false if the file cannot be opened or is not a valid JSON array.
  static bool load_rules_config(const std::string &json_path);

  /// Returns the rules parsed by the last load_rules_config() call.
  static const std::vector<std::shared_ptr<rules::Rule>> &loaded_rules();

  /// Returns the sensor config parsed by the last load_sensor_config() call.
  /// @note Not called anywhere in production code — sensors are loaded directly
  ///       inside Pipeline::initialize().
  static const sensors::SensorConfig &sensor_config();

private:
  static std::vector<std::shared_ptr<rules::Rule>> loaded_rules_;
  static sensors::SensorConfig sensor_config_;
};

} // namespace astralog
