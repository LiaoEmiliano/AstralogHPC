#pragma once

#include <string>
#include <vector>

namespace astralog::sensors {

/// One sensor entry from the spacecraft's YAML manifest.
struct Sensor {
  std::string id;            ///<
  std::string sampling_rate; ///<
  std::string unit;          ///<
};

/// Parsed view of the sensor manifest YAML. Loaded once at startup via
/// Pipeline::initialize() and consulted by JsonValidatorFilter to reject
/// packets with unknown sensor_ids.
class SensorConfig {
public:
  /// Reads @p yaml_path from disk, then delegates to parse().
  /// @return false if the file cannot be opened.
  bool load(const std::string &yaml_path);

  /// Parses a minimal flat YAML manifest (sensors list + spacecraft_id scalar)
  /// from an in-memory string. Called by load() and directly in unit tests.
  /// @return Always true (malformed entries are silently skipped).
  bool parse(const std::string &yaml_content);

  /// Resets sensors_ and spacecraft_id_. Called internally by parse() before
  /// re-populating; public to allow reuse of a SensorConfig instance.
  /// @note Not called from production code outside of parse().
  void clear();

  /// All sensors declared in the manifest.
  const std::vector<Sensor> &sensors() const { return sensors_; }
  /// Top-level spacecraft_id field from the manifest.
  const std::string &spacecraft_id() const { return spacecraft_id_; }

  size_t size() const { return sensors_.size(); }
  /// True when no manifest has been loaded; validator then accepts any
  /// sensor_id.
  bool empty() const { return sensors_.empty(); }

  /// @return true if @p sensor_id matches any loaded sensor.
  bool contains(const std::string &sensor_id) const;
  /// @return Pointer to the matching Sensor, or nullptr if not found.
  const Sensor *find(const std::string &sensor_id) const;

private:
  std::vector<Sensor> sensors_;
  std::string spacecraft_id_;
};

} // namespace astralog::sensors
