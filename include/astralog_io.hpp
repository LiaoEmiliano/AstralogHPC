#pragma once

#include "astralog_data.hpp"
#include <unordered_set>

namespace astralog::log {

/// Common interface for output sinks. Pipeline::dispatch_outcomes() calls
/// write_nominal() / write_anomaly() for each outcome, then flush() at the end.
class OutputSink {
public:
  virtual ~OutputSink() = default;

  /// Write one timestamp's nominal (non-anomalous) sensors.
  virtual void
  write_nominal(const data::TimestampEvaluationOutcome &outcome) = 0;
  /// Write one triggered rule record.
  virtual void write_anomaly(const data::TimestampAnomalyRecord &record) = 0;
  /// Drain the in-memory buffer to disk (appends to the output file).
  virtual void flush() = 0;
};

/// Appends nominal sensor readings to a CSV file in the format:
/// `<timestamp>;NOMINAL;<sensor_id>:<value>|...`
class CsvSink : public OutputSink {
public:
  /// @param filepath Path to the output CSV file (created/appended on flush()).
  explicit CsvSink(const std::string &filepath);

  /// Formats each (sensor_id, value) pair and buffers the line.
  void write_nominal(const data::TimestampEvaluationOutcome &outcome) override;
  /// No-op: CsvSink only records nominal readings, not anomalies.
  void write_anomaly(const data::TimestampAnomalyRecord &record) override {};
  /// Appends buffered lines to filepath_ and clears the buffer.
  void flush() override;

private:
  std::string filepath_;
  std::vector<std::string> buffer_;
};

/// Appends anomaly records to a log file in the format:
/// `<timestamp>;<rule_id>;<priority>;<sensor_ids>;<values>`
///
/// Deduplicates by (timestamp, rule_id) so repeat evaluations don't double-log.
class LogSink : public OutputSink {
public:
  /// @param filepath Path to the output log file (created/appended on flush()).
  explicit LogSink(const std::string &filepath);

  /// No-op: LogSink only records anomalies, not nominal outcomes.
  void write_nominal(const data::TimestampEvaluationOutcome &outcome) override {
  }
  /// Buffers the record if (timestamp + rule_id) has not been emitted before.
  void write_anomaly(const data::TimestampAnomalyRecord &record) override;
  /// Appends buffered lines to filepath_ and clears the buffer.
  void flush() override;

private:
  std::string filepath_;
  std::vector<std::string> buffer_;
  std::unordered_set<std::string>
      emitted_alarm_keys_; ///< Guards against duplicate alarms.
};

} // namespace astralog::log
