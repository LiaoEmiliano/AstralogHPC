#include "astralog_io.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

using astralog::data::TimestampAnomalyRecord;
using astralog::data::TimestampEvaluationOutcome;
using astralog::log::CsvSink;
using astralog::log::LogSink;

namespace fs = std::filesystem;

namespace {

std::string read_file(const fs::path &p) {
  std::ifstream in(p);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

} // namespace

class IoSinkTest : public ::testing::Test {
protected:
  fs::path csv_path;
  fs::path log_path;

  void SetUp() override {
    const std::string name =
        ::testing::UnitTest::GetInstance()->current_test_info()->name();
    fs::path base = fs::temp_directory_path();
    csv_path = base / ("astralog_" + name + ".csv");
    log_path = base / ("astralog_" + name + ".log");
    fs::remove(csv_path);
    fs::remove(log_path);
  }

  void TearDown() override {
    fs::remove(csv_path);
    fs::remove(log_path);
  }
};

TEST_F(IoSinkTest, CsvSinkWritesAggregatedNominalLine) {
  TimestampEvaluationOutcome outcome{
      "2026-01-01T00:00:00Z", {{"TEMP-01", 25.5}, {"PRES-01", 101.3}}, {}};
  CsvSink sink(csv_path.string());
  sink.write_nominal(outcome);
  sink.flush();

  EXPECT_EQ(read_file(csv_path),
            "2026-01-01T00:00:00Z;NOMINAL;TEMP-01:25.5|PRES-01:101.3\n");
}

TEST_F(IoSinkTest, CsvSinkWritesSingleSensorNominalLine) {
  TimestampEvaluationOutcome outcome{
      "2026-01-01T00:00:00Z", {{"TEMP-01", 25.5}}, {}};
  CsvSink sink(csv_path.string());
  sink.write_nominal(outcome);
  sink.flush();

  EXPECT_EQ(read_file(csv_path), "2026-01-01T00:00:00Z;NOMINAL;TEMP-01:25.5\n");
}

TEST_F(IoSinkTest, CsvSinkAppendsAcrossFlushes) {
  CsvSink sink(csv_path.string());
  sink.write_nominal({"t1", {{"S-1", 1.0}}, {}});
  sink.flush();
  sink.write_nominal({"t2", {{"S-2", 2.0}}, {}});
  sink.flush();

  EXPECT_EQ(read_file(csv_path), "t1;NOMINAL;S-1:1\nt2;NOMINAL;S-2:2\n");
}

TEST_F(IoSinkTest, LogSinkWritesAnomalyLineWithPriority) {
  TimestampAnomalyRecord rec{
      "2026-01-01T00:00:05Z", "R1", "MEDIUM", {"TEMP-01"}, {51.2}};
  LogSink sink(log_path.string());
  sink.write_anomaly(rec);
  sink.flush();

  EXPECT_EQ(read_file(log_path),
            "2026-01-01T00:00:05Z;R1;MEDIUM;TEMP-01;51.2\n");
}

TEST_F(IoSinkTest, LogSinkWritesCorrelationAnomalyLine) {
  TimestampAnomalyRecord rec{"2026-01-01T00:00:05Z",
                             "R4",
                             "HIGH",
                             {"TEMP-01", "PRES-01"},
                             {51.2, 98.0}};
  LogSink sink(log_path.string());
  sink.write_anomaly(rec);
  sink.flush();

  EXPECT_EQ(read_file(log_path),
            "2026-01-01T00:00:05Z;R4;HIGH;TEMP-01,PRES-01;51.2,98\n");
}

TEST_F(IoSinkTest, LogSinkDeduplicatesSameTimestampAndRule) {
  TimestampAnomalyRecord rec{
      "2026-01-01T00:00:05Z", "R1", "MEDIUM", {"TEMP-01"}, {51.2}};
  LogSink sink(log_path.string());
  sink.write_anomaly(rec);
  sink.write_anomaly(rec);
  sink.flush();

  EXPECT_EQ(read_file(log_path),
            "2026-01-01T00:00:05Z;R1;MEDIUM;TEMP-01;51.2\n");
}

TEST_F(IoSinkTest, LogSinkIgnoresNominal) {
  TimestampEvaluationOutcome outcome{
      "2026-01-01T00:00:00Z", {{"TEMP-01", 25.5}}, {}};
  LogSink sink(log_path.string());
  sink.write_nominal(outcome);
  sink.flush();

  EXPECT_FALSE(fs::exists(log_path));
}

TEST_F(IoSinkTest, FlushOnEmptyBufferDoesNotThrow) {
  LogSink sink(log_path.string());
  EXPECT_NO_THROW(sink.flush());
  EXPECT_FALSE(fs::exists(log_path));
}
