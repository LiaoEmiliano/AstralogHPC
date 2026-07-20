#include "astralog_sensors.hpp"
#include "test_paths.hpp"

#include <gtest/gtest.h>

#include <string>

using astralog::sensors::SensorConfig;

namespace {

const char *kManifest = R"(sensors:
- id: TEMP-001
  sampling_rate: 1Hz
  unit: Celsius
- id: PRES-002
  sampling_rate: 1Hz
  unit: Bar
- id: HUM-005
  sampling_rate: 1Hz
  unit: '%'
spacecraft_id: GEN-2415
)";

} // namespace

// Parse the canonical manifest layout.
TEST(SensorConfig, ParsesSensorsAndSpacecraftId) {
  SensorConfig config;
  ASSERT_TRUE(config.parse(kManifest));
  EXPECT_EQ(config.size(), 3u);
  EXPECT_EQ(config.spacecraft_id(), "GEN-2415");

  const auto *temp = config.find("TEMP-001");
  ASSERT_NE(temp, nullptr);
  EXPECT_EQ(temp->sampling_rate, "1Hz");
  EXPECT_EQ(temp->unit, "Celsius");
}

// Quoted scalar values (e.g. the percent unit) must keep their inner content.
TEST(SensorConfig, StripsQuotesFromValues) {
  SensorConfig config;
  ASSERT_TRUE(config.parse(kManifest));
  const auto *hum = config.find("HUM-005");
  ASSERT_NE(hum, nullptr);
  EXPECT_EQ(hum->unit, "%");
}

// contains()/find() membership helpers.
TEST(SensorConfig, MembershipHelpers) {
  SensorConfig config;
  ASSERT_TRUE(config.parse(kManifest));
  EXPECT_TRUE(config.contains("PRES-002"));
  EXPECT_FALSE(config.contains("DOES-NOT-EXIST"));
  EXPECT_EQ(config.find("DOES-NOT-EXIST"), nullptr);
}

// Blank lines and comments are ignored.
TEST(SensorConfig, IgnoresBlankLinesAndComments) {
  const char *yaml = R"(# spacecraft manifest
sensors:

- id: TEMP-001
  unit: Celsius

# trailing comment
spacecraft_id: SAT-9
)";
  SensorConfig config;
  ASSERT_TRUE(config.parse(yaml));
  EXPECT_EQ(config.size(), 1u);
  EXPECT_EQ(config.spacecraft_id(), "SAT-9");
}

// An empty document is valid but yields no sensors.
TEST(SensorConfig, EmptyContentYieldsEmptyConfig) {
  SensorConfig config;
  ASSERT_TRUE(config.parse(""));
  EXPECT_TRUE(config.empty());
}

// A missing file is reported as a load failure.
TEST(SensorConfig, MissingFileReturnsFalse) {
  SensorConfig config;
  EXPECT_FALSE(config.load("/nonexistent/astralog_sensors.yaml"));
}

// Parse the actual manifest shipped under example_data/.
TEST(SensorConfig, ParsesBundledExampleManifest) {
  const std::string path =
      astralog::test::example_data_file("Current_sensors_sat_alpha.yaml");
  SensorConfig config;
  ASSERT_TRUE(config.load(path));
  EXPECT_EQ(config.size(), 12u);
  EXPECT_EQ(config.spacecraft_id(), "GEN-2415");
  EXPECT_TRUE(config.contains("TEMP-012"));

  const auto *flow = config.find("FLOW-006");
  ASSERT_NE(flow, nullptr);
  EXPECT_EQ(flow->unit, "L/s");
}
