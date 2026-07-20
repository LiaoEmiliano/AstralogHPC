#include "astralog_data.hpp"

// comment

namespace astralog::data {

std::optional<Measurement> Measurement::from_json(const json &json) {
  // Schema check: all mandatory fields must be present.
  if (!json.contains("timestamp") || !json.contains("sensor_id") ||
      !json.contains("value") || !json.contains("priority")) {
    return std::nullopt;
  }

  // Type check: value must be numerical, the rest must be strings.
  if (!json["value"].is_number() || !json["timestamp"].is_string() ||
      !json["sensor_id"].is_string() || !json["priority"].is_string()) {
    return std::nullopt;
  }

  Measurement m;
  m.timestamp = json["timestamp"].get<std::string>();
  m.sensor_id = json["sensor_id"].get<std::string>();
  m.value = json["value"].get<double>();
  m.priority = json["priority"].get<std::string>();

  if (!m.is_valid()) {
    return std::nullopt;
  }
  return m;
}

bool Measurement::is_valid() const {
  if (timestamp.empty() || sensor_id.empty() || priority.empty()) {
    return false;
  }

  // Timestamp must be a minimal ISO 8601 datetime: YYYY-MM-DDTHH:MM:SS
  if (timestamp.size() < 19 || timestamp[4] != '-' || timestamp[7] != '-' ||
      timestamp[10] != 'T' || timestamp[13] != ':' || timestamp[16] != ':') {
    return false;
  }

  // Priority must be one of the three recognised levels.
  if (priority != "HIGH" && priority != "MEDIUM" && priority != "LOW") {
    return false;
  }

  return true;
}

MeasurementBatch::MeasurementBatch(size_t capacity) : capacity_(capacity) {
  values_.reserve(capacity);
  sensor_ids_.reserve(capacity);
  timestamps_.reserve(capacity);
}

void MeasurementBatch::add(const Measurement &m) {
  values_.push_back(m.value);
  sensor_ids_.push_back(m.sensor_id);
  timestamps_.push_back(m.timestamp);
  ++count_;
}

void MeasurementBatch::clear() {
  values_.clear();
  sensor_ids_.clear();
  timestamps_.clear();
  count_ = 0;
}
} // namespace astralog::data
