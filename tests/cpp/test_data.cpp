#include "astralog_data.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

using astralog::data::Measurement;
using astralog::data::MeasurementBatch;
using json = nlohmann::json;

namespace {

json make_valid_json() {
  return json{{"timestamp", "2026-04-14T08:11:27Z"},
              {"sensor_id", "TEMP-001"},
              {"value", 35.979},
              {"priority", "MEDIUM"}};
}

} // namespace

// test the measurement from json method
TEST(MeasurementFromJson, ValidPacketIsParsed) {
  auto m = Measurement::from_json(make_valid_json());
  ASSERT_TRUE(m.has_value());
  EXPECT_EQ(m->timestamp, "2026-04-14T08:11:27Z");
  EXPECT_EQ(m->sensor_id, "TEMP-001");
  EXPECT_DOUBLE_EQ(m->value, 35.979);
  EXPECT_EQ(m->priority, "MEDIUM");
}

// test the measurement from json method with an integer value
TEST(MeasurementFromJson, IntegerValueIsAccepted) {
  json j = make_valid_json();
  j["value"] = 42; // JSON integer is still is_number()
  auto m = Measurement::from_json(j);
  ASSERT_TRUE(m.has_value());
  EXPECT_DOUBLE_EQ(m->value, 42.0);
}

// test the measurement from json method with a missing mandatory field
TEST(MeasurementFromJson, MissingMandatoryFieldIsRejected) {
  json j = make_valid_json();
  j.erase("value"); // schema error
  EXPECT_FALSE(Measurement::from_json(j).has_value());
}

// test the measurement from json method with a non-numeric value
TEST(MeasurementFromJson, NonNumericValueIsRejected) {
  json j = make_valid_json();
  j["value"] = "not_a_number"; // type error
  EXPECT_FALSE(Measurement::from_json(j).has_value());
}

// test the measurement from json method with a non-string sensor id
TEST(MeasurementFromJson, NonStringSensorIdIsRejected) {
  json j = make_valid_json();
  j["sensor_id"] = 123; // type error
  EXPECT_FALSE(Measurement::from_json(j).has_value());
}

// test the measurement from json method with an empty mandatory string
TEST(MeasurementFromJson, EmptyMandatoryStringIsRejected) {
  json j = make_valid_json();
  j["timestamp"] = ""; // fails is_valid()
  EXPECT_FALSE(Measurement::from_json(j).has_value());
}

// test the measurement is valid method
TEST(MeasurementIsValid, FullyPopulatedIsValid) {
  Measurement m{"2026-06-08T01:03:40Z", "S-1", 1.0, "HIGH"};
  EXPECT_TRUE(m.is_valid());
}

// test the measurement is valid method with empty fields
TEST(MeasurementIsValid, EmptyFieldsAreInvalid) {
  EXPECT_FALSE((Measurement{"", "S-1", 1.0, "HIGH"}).is_valid());
  EXPECT_FALSE((Measurement{"ts", "", 1.0, "HIGH"}).is_valid());
  EXPECT_FALSE((Measurement{"ts", "S-1", 1.0, ""}).is_valid());
}

// test the measurement batch default constructor
TEST(MeasurementBatch, DefaultIsEmpty) {
  MeasurementBatch b;
  EXPECT_TRUE(b.empty());
  EXPECT_EQ(b.size(), 0u);
}

// test the measurement batch add method
TEST(MeasurementBatch, AddStoresColumnsInOrder) {
  MeasurementBatch b(4);
  b.add(Measurement{"ts-1", "S-1", 1.5, "HIGH"});
  b.add(Measurement{"ts-2", "S-2", 2.5, "LOW"});

  EXPECT_EQ(b.size(), 2u);
  EXPECT_FALSE(b.empty());

  ASSERT_EQ(b.values().size(), 2u);
  EXPECT_DOUBLE_EQ(b.values()[0], 1.5);
  EXPECT_DOUBLE_EQ(b.values()[1], 2.5);
  EXPECT_EQ(b.sensor_ids()[0], "S-1");
  EXPECT_EQ(b.sensor_ids()[1], "S-2");
  EXPECT_EQ(b.timestamps()[0], "ts-1");
  EXPECT_EQ(b.timestamps()[1], "ts-2");
}

// test the measurement batch is full method
TEST(MeasurementBatch, IsFullRespectsCapacity) {
  MeasurementBatch b(2);
  EXPECT_FALSE(b.is_full());
  b.add(Measurement{"ts", "S-1", 1.0, "LOW"});
  EXPECT_FALSE(b.is_full());
  b.add(Measurement{"ts", "S-2", 2.0, "LOW"});
  EXPECT_TRUE(b.is_full());
}

// test the measurement batch clear method
TEST(MeasurementBatch, ClearResetsState) {
  MeasurementBatch b(2);
  b.add(Measurement{"ts", "S-1", 1.0, "LOW"});
  b.clear();
  EXPECT_TRUE(b.empty());
  EXPECT_EQ(b.size(), 0u);
  EXPECT_TRUE(b.values().empty());
  EXPECT_TRUE(b.sensor_ids().empty());
  EXPECT_TRUE(b.timestamps().empty());
}
