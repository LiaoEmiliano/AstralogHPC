#include "astralog_io.hpp"
#include <format>
#include <fstream>

namespace astralog::log {

namespace {

std::string format_sensor_value(double value) {
  return std::format("{:g}", value);
}

std::string join_strings(const std::vector<std::string> &parts, char sep) {
  std::string result;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) {
      result += sep;
    }
    result += parts[i];
  }
  return result;
}

std::string join_values(const std::vector<double> &values, char sep) {
  std::string result;
  for (size_t i = 0; i < values.size(); ++i) {
    if (i > 0) {
      result += sep;
    }
    result += format_sensor_value(values[i]);
  }
  return result;
}

} // namespace

CsvSink::CsvSink(const std::string &filepath) : filepath_(filepath) {}

void CsvSink::write_nominal(const data::TimestampEvaluationOutcome &outcome) {
  if (outcome.sensors.empty()) {
    return;
  }
  std::vector<std::string> sensor_parts;
  sensor_parts.reserve(outcome.sensors.size());
  for (const auto &[sensor_id, value] : outcome.sensors) {
    sensor_parts.push_back(
        std::format("{}:{}", sensor_id, format_sensor_value(value)));
  }
  buffer_.push_back(std::format("{};NOMINAL;{}", outcome.timestamp,
                                join_strings(sensor_parts, '|')));
}

void CsvSink::flush() {
  if (buffer_.empty()) {
    return;
  }
  std::ofstream out(filepath_, std::ios::app);
  for (const auto &line : buffer_) {
    out << line << '\n';
  }
  buffer_.clear();
}

LogSink::LogSink(const std::string &filepath) : filepath_(filepath) {}

void LogSink::write_anomaly(const data::TimestampAnomalyRecord &record) {
  const std::string key = record.timestamp + '\x1f' + record.rule_id;
  if (!emitted_alarm_keys_.insert(key).second) {
    return;
  }
  buffer_.push_back(std::format(
      "{};{};{};{};{}", record.timestamp, record.rule_id, record.priority,
      join_strings(record.sensor_ids, ','), join_values(record.values, ',')));
}

void LogSink::flush() {
  if (buffer_.empty()) {
    return;
  }
  std::ofstream out(filepath_, std::ios::app);
  for (const auto &line : buffer_) {
    out << line << '\n';
  }
  buffer_.clear();
}

} // namespace astralog::log
