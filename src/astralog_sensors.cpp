#include "astralog_sensors.hpp"

#include <fstream>
#include <sstream>

namespace astralog::sensors {

namespace {

// Trim leading/trailing ASCII whitespace.
std::string trim(const std::string &s) {
  size_t begin = s.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return "";
  }
  size_t end = s.find_last_not_of(" \t\r\n");
  return s.substr(begin, end - begin + 1);
}

// Remove a single pair of surrounding single or double quotes, if present.
std::string strip_quotes(const std::string &s) {
  if (s.size() >= 2 && (s.front() == '\'' || s.front() == '"') &&
      s.front() == s.back()) {
    return s.substr(1, s.size() - 2);
  }
  return s;
}

// Split a "key: value" YAML scalar entry. Returns false if there is no colon.
bool split_key_value(const std::string &entry, std::string &key,
                     std::string &value) {
  size_t colon = entry.find(':');
  if (colon == std::string::npos) {
    return false;
  }
  key = trim(entry.substr(0, colon));
  value = strip_quotes(trim(entry.substr(colon + 1)));
  return true;
}

void assign_sensor_field(Sensor &sensor, const std::string &key,
                         const std::string &value) {
  if (key == "id") {
    sensor.id = value;
  } else if (key == "sampling_rate") {
    sensor.sampling_rate = value;
  } else if (key == "unit") {
    sensor.unit = value;
  }
  // Unknown keys are tolerated and ignored for forward compatibility.
}

} // namespace

bool SensorConfig::contains(const std::string &sensor_id) const {
  return find(sensor_id) != nullptr;
}

const Sensor *SensorConfig::find(const std::string &sensor_id) const {
  for (const auto &sensor : sensors_) {
    if (sensor.id == sensor_id) {
      return &sensor;
    }
  }
  return nullptr;
}

void SensorConfig::clear() {
  sensors_.clear();
  spacecraft_id_.clear();
}

bool SensorConfig::load(const std::string &yaml_path) {
  std::ifstream in(yaml_path);
  if (!in) {
    return false;
  }
  std::stringstream buffer;
  buffer << in.rdbuf();
  return parse(buffer.str());
}

// Minimal, schema-specific YAML reader for the flat sensor manifest: a
// "sensors" sequence of mappings plus top-level scalars. Supporting only this
// regular structure keeps the project on a single third-party dependency
// (nlohmann_json) with no full YAML library.
bool SensorConfig::parse(const std::string &yaml_content) {
  clear();

  std::istringstream stream(yaml_content);
  std::string raw_line;
  bool in_sensors = false;

  while (std::getline(stream, raw_line)) {
    if (!raw_line.empty() && raw_line.back() == '\r') {
      raw_line.pop_back();
    }

    const std::string content = trim(raw_line);
    if (content.empty() || content[0] == '#') {
      continue;
    }

    const bool indented = raw_line.find_first_not_of(" \t") != 0;
    const bool is_list_item = content.rfind("- ", 0) == 0 || content == "-";

    if (is_list_item) {
      // Start of a new sensor entry; the dash may carry the first attribute,
      // e.g. "- id: TEMP-001".
      in_sensors = true;
      sensors_.emplace_back();
      const std::string remainder = trim(content.substr(1));
      std::string key, value;
      if (!remainder.empty() && split_key_value(remainder, key, value)) {
        assign_sensor_field(sensors_.back(), key, value);
      }
      continue;
    }

    std::string key, value;
    if (!split_key_value(content, key, value)) {
      continue;
    }

    if (indented && in_sensors && !sensors_.empty()) {
      // Continuation attribute of the current sensor mapping.
      assign_sensor_field(sensors_.back(), key, value);
      continue;
    }

    // Top-level key.
    if (key == "sensors") {
      in_sensors = true;
    } else if (key == "spacecraft_id") {
      spacecraft_id_ = value;
      in_sensors = false;
    } else {
      in_sensors = false;
    }
  }

  return true;
}

} // namespace astralog::sensors
