#include "astralog_data.hpp"
#include "astralog_input.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

using astralog::data::Measurement;
using astralog::input::CsvFileSource;
using astralog::input::JsonLinesSource;
using json = nlohmann::json;

namespace fs = std::filesystem;

namespace {

fs::path write_temp(const std::string &name, const std::string &content) {
  fs::path p = fs::temp_directory_path() / ("astralog_in_" + name);
  std::ofstream out(p, std::ios::trunc);
  out << content;
  return p;
}

} // namespace

class InputSourceTest : public ::testing::Test {
protected:
  std::string test_name() const {
    return ::testing::UnitTest::GetInstance()->current_test_info()->name();
  }
};

// test the csv file source
TEST_F(InputSourceTest, CsvSkipsHeaderAndParsesRows) {
  const std::string csv = "timestamp,sensor_id,value,priority\n"
                          "2026-01-01T00:00:00Z,TEMP-01,25.5,HIGH\n"
                          "2026-01-01T00:00:01Z,PRES-02,36.402,LOW\n";
  fs::path p = write_temp(test_name() + ".csv", csv);

  CsvFileSource src(p.string());
  auto packets = src.read_all();
  ASSERT_EQ(packets.size(), 2u);

  json p0 = json::parse(packets[0]);
  EXPECT_EQ(p0["timestamp"], "2026-01-01T00:00:00Z");
  EXPECT_EQ(p0["sensor_id"], "TEMP-01");
  EXPECT_TRUE(p0["value"].is_number());
  EXPECT_DOUBLE_EQ(p0["value"].get<double>(), 25.5);
  EXPECT_EQ(p0["priority"], "HIGH");

  fs::remove(p);
}

// test the csv file source with a non-numeric value
TEST_F(InputSourceTest, CsvKeepsNonNumericValueAsString) {
  const std::string csv = "timestamp,sensor_id,value,priority\n"
                          "2026-01-01T00:00:00Z,PRES-02,corrupted,LOW\n";
  fs::path p = write_temp(test_name() + ".csv", csv);

  CsvFileSource src(p.string());
  auto packets = src.read_all();
  ASSERT_EQ(packets.size(), 1u);

  json pkt = json::parse(packets[0]);
  EXPECT_TRUE(pkt["value"].is_string());
  EXPECT_EQ(pkt["value"], "corrupted");
  EXPECT_FALSE(Measurement::from_json(pkt).has_value());

  fs::remove(p);
}

// test the csv file source with a short row that omits missing fields
TEST_F(InputSourceTest, CsvShortRowOmitsMissingFields) {
  const std::string csv = "timestamp,sensor_id,value,priority\n"
                          "2026-01-01T00:00:00Z,VOLT-03\n";
  fs::path p = write_temp(test_name() + ".csv", csv);

  CsvFileSource src(p.string());
  auto packets = src.read_all();
  ASSERT_EQ(packets.size(), 1u);

  json pkt = json::parse(packets[0]);
  EXPECT_EQ(pkt["sensor_id"], "VOLT-03");
  EXPECT_FALSE(pkt.contains("value"));
  EXPECT_FALSE(pkt.contains("priority"));
  EXPECT_FALSE(Measurement::from_json(pkt).has_value());

  fs::remove(p);
}

// test the csv file source with blank lines
TEST_F(InputSourceTest, CsvSkipsBlankLines) {
  const std::string csv = "timestamp,sensor_id,value,priority\n"
                          "2026-01-01T00:00:00Z,TEMP-01,1.0,LOW\n"
                          "\n"
                          "2026-01-01T00:00:01Z,TEMP-02,2.0,LOW\n";
  fs::path p = write_temp(test_name() + ".csv", csv);

  CsvFileSource src(p.string());
  EXPECT_EQ(src.read_all().size(), 2u);

  fs::remove(p);
}

// test the csv file source with a missing file
TEST_F(InputSourceTest, MissingFileYieldsNoPackets) {
  CsvFileSource src("/nonexistent/path/astralog_does_not_exist.csv");
  EXPECT_TRUE(src.read_all().empty());
}

// test the json lines source
TEST_F(InputSourceTest, JsonLinesForwardsLinesVerbatim) {
  const std::string content = "{\"a\":1}\n"
                              "\n"
                              "{\"b\":2}\n";
  fs::path p = write_temp(test_name() + ".txt", content);

  JsonLinesSource src(p.string());
  auto packets = src.read_all();
  ASSERT_EQ(packets.size(), 2u);
  EXPECT_EQ(packets[0], "{\"a\":1}");
  EXPECT_EQ(packets[1], "{\"b\":2}");

  fs::remove(p);
}

// test the for_each method
TEST_F(InputSourceTest, ForEachStreamsEveryPacket) {
  const std::string csv = "timestamp,sensor_id,value,priority\n"
                          "t,S-1,1.0,LOW\n"
                          "t,S-2,2.0,LOW\n"
                          "t,S-3,3.0,LOW\n";
  fs::path p = write_temp(test_name() + ".csv", csv);

  CsvFileSource src(p.string());
  int count = 0;
  src.for_each([&count](const std::string &) { ++count; });
  EXPECT_EQ(count, 3);

  fs::remove(p);
}
