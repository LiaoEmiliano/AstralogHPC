#include "astralog_rules.hpp"
#include "astralog_system_initializer.hpp"
#include "test_paths.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <memory>
#include <string>
#include <vector>

using astralog::EvaluationResult;
using astralog::Priority;
using astralog::RuleType;
using astralog::SystemInitializer;
using astralog::rules::Rule;
using json = nlohmann::json;

namespace {

std::shared_ptr<Rule> parse_one(const json &j) {
  std::vector<std::shared_ptr<Rule>> ctx;
  return Rule::from_json(j, ctx);
}

} // namespace

// A well-formed simple rule maps every field from the rules.json schema.
TEST(RuleFromJson, ParsesSimpleRule) {
  json j = {{"rule_id", "R002"}, {"type", "simple"}, {"sensor_id", "TEMP-012"},
            {"operator", ">"},   {"value", 94.25},   {"priority", "HIGH"}};
  auto rule = parse_one(j);
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->id(), "R002");
  EXPECT_EQ(rule->type(), RuleType::SIMPLE);
  EXPECT_EQ(rule->sensor_id(), "TEMP-012");
  ASSERT_TRUE(rule->priority().has_value());
  EXPECT_EQ(*rule->priority(), Priority::HIGH);

  EXPECT_EQ(rule->evaluate("TEMP-012", 95.0), EvaluationResult::ANOMALY);
  EXPECT_EQ(rule->evaluate("TEMP-012", 90.0), EvaluationResult::NOMINAL);
  EXPECT_EQ(rule->evaluate("OTHER", 95.0), EvaluationResult::NOMINAL);
}

// A stateful rule requires consecutive_measurements.
TEST(RuleFromJson, ParsesStatefulRule) {
  json j = {{"rule_id", "R001"},
            {"type", "stateful"},
            {"sensor_id", "FLOW-006"},
            {"operator", "<"},
            {"value", 78.48},
            {"priority", "MEDIUM"},
            {"consecutive_measurements", 5}};
  auto rule = parse_one(j);
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->type(), RuleType::STATEFUL);
}

// Missing consecutive_measurements makes a stateful rule invalid.
TEST(RuleFromJson, StatefulWithoutConsecutiveIsRejected) {
  json j = {{"rule_id", "R001"},       {"type", "stateful"},
            {"sensor_id", "FLOW-006"}, {"operator", "<"},
            {"value", 78.48},          {"priority", "MEDIUM"}};
  EXPECT_EQ(parse_one(j), nullptr);
}

// Correlation rules resolve their parents from already-parsed rules.
TEST(RuleFromJson, ParsesCorrelationRuleWithKnownParents) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_one({{"rule_id", "R008"},
                           {"type", "simple"},
                           {"sensor_id", "TEMP-001"},
                           {"operator", ">"},
                           {"value", 73.38},
                           {"priority", "MEDIUM"}}));
  ctx.push_back(parse_one({{"rule_id", "R010"},
                           {"type", "simple"},
                           {"sensor_id", "TEMP-011"},
                           {"operator", "<"},
                           {"value", 80.59},
                           {"priority", "HIGH"}}));

  json corr = {{"rule_id", "R011"},
               {"type", "correlation"},
               {"logic", "AND"},
               {"conditions", {"R008", "R010"}},
               {"priority", "MEDIUM"}};
  auto rule = Rule::from_json(corr, ctx);
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->type(), RuleType::CORRELATION);
}

// A correlation referencing an unknown parent is rejected.
TEST(RuleFromJson, CorrelationWithUnknownParentIsRejected) {
  std::vector<std::shared_ptr<Rule>> ctx;
  json corr = {{"rule_id", "R011"},
               {"type", "correlation"},
               {"logic", "AND"},
               {"conditions", {"R008", "R010"}},
               {"priority", "MEDIUM"}};
  EXPECT_EQ(Rule::from_json(corr, ctx), nullptr);
}

// Schema violations are rejected.
TEST(RuleFromJson, RejectsMalformedRules) {
  EXPECT_EQ(parse_one({{"type", "simple"},
                       {"sensor_id", "T"},
                       {"operator", ">"},
                       {"value", 1.0},
                       {"priority", "LOW"}}),
            nullptr); // missing rule_id
  EXPECT_EQ(parse_one({{"rule_id", "R1"}, {"type", "bogus"}}),
            nullptr); // unknown type
  EXPECT_EQ(parse_one({{"rule_id", "R1"},
                       {"type", "simple"},
                       {"sensor_id", "T"},
                       {"operator", ">"},
                       {"value", 1.0},
                       {"priority", "URGENT"}}),
            nullptr); // bad priority
  EXPECT_EQ(parse_one({{"rule_id", "R1"},
                       {"type", "simple"},
                       {"sensor_id", "T"},
                       {"operator", ">"},
                       {"value", "high"},
                       {"priority", "LOW"}}),
            nullptr); // non-numeric value
}

// load_rules_config reads the bundled example file and resolves all 20 rules,
// including the two correlation rules (R011, R019).
TEST(LoadRules, LoadsBundledExampleRules) {
  const std::string path =
      astralog::test::example_data_file("Current_rules_sat_alpha.json");
  ASSERT_TRUE(SystemInitializer::load_rules_config(path));
  EXPECT_EQ(SystemInitializer::loaded_rules().size(), 20u);
}

// A missing rules file is reported as failure.
TEST(LoadRules, MissingFileReturnsFalse) {
  EXPECT_FALSE(SystemInitializer::load_rules_config("/nonexistent/rules.json"));
}

// ── SimpleRule behaviour ─────────────────────────────────────────────────────

TEST(SimpleRule, LessFiresBelowThreshold) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "simple"},
                         {"sensor_id", "S"},
                         {"operator", "<"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->evaluate("S", 30.0), EvaluationResult::ANOMALY);
  EXPECT_EQ(rule->evaluate("S", 60.0), EvaluationResult::NOMINAL);
}

TEST(SimpleRule, BoundaryValueIsNominalForBothOperators) {
  // Strict inequality: value == threshold must always be NOMINAL.
  auto gt = parse_one({{"rule_id", "R1"},
                       {"type", "simple"},
                       {"sensor_id", "S"},
                       {"operator", ">"},
                       {"value", 50.0},
                       {"priority", "LOW"}});
  auto lt = parse_one({{"rule_id", "R2"},
                       {"type", "simple"},
                       {"sensor_id", "S"},
                       {"operator", "<"},
                       {"value", 50.0},
                       {"priority", "LOW"}});
  ASSERT_NE(gt, nullptr);
  ASSERT_NE(lt, nullptr);
  EXPECT_EQ(gt->evaluate("S", 50.0), EvaluationResult::NOMINAL);
  EXPECT_EQ(lt->evaluate("S", 50.0), EvaluationResult::NOMINAL);
}

TEST(SimpleRule, WrongSensorIsAlwaysNominal) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "simple"},
                         {"sensor_id", "TEMP-01"},
                         {"operator", ">"},
                         {"value", 0.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->evaluate("PRES-01", 9999.0), EvaluationResult::NOMINAL);
}

// ── StepDifferenceRule behaviour ─────────────────────────────────────────────

TEST(StepDifferenceRule, FirstEvaluationIsAlwaysNominal) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 1.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  // No previous value stored yet — any magnitude returns NOMINAL.
  EXPECT_EQ(rule->evaluate("S", 9999.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, GreaterFiresOnLargeUpwardJump) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 10.0); // sets prev = 10
  // 80 > 10 + 50 = 60 → ANOMALY
  EXPECT_EQ(rule->evaluate("S", 80.0), EvaluationResult::ANOMALY);
}

TEST(StepDifferenceRule, GreaterNominalOnJumpBelowThreshold) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 10.0);
  // 55 < 10 + 50 = 60 → NOMINAL
  EXPECT_EQ(rule->evaluate("S", 55.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, GreaterExactlyAtThresholdIsNominal) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 10.0);
  // 60 NOT > 10 + 50 = 60 → NOMINAL (strict >)
  EXPECT_EQ(rule->evaluate("S", 60.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, LessFiresOnLargeDownwardDrop) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", "<"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 100.0); // sets prev = 100
  // 40 < 100 - 50 = 50 → ANOMALY
  EXPECT_EQ(rule->evaluate("S", 40.0), EvaluationResult::ANOMALY);
}

TEST(StepDifferenceRule, LessNominalOnSmallDrop) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", "<"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 100.0);
  // 60 > 100 - 50 = 50 → NOMINAL
  EXPECT_EQ(rule->evaluate("S", 60.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, LessExactlyAtThresholdIsNominal) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", "<"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 100.0);
  // 50 NOT < 100 - 50 = 50 → NOMINAL (strict <)
  EXPECT_EQ(rule->evaluate("S", 50.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, LessNominalOnUpwardMove) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", "<"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 10.0);
  // Moving up: 200 > 10 - 50 = -40 → never fires the drop rule
  EXPECT_EQ(rule->evaluate("S", 200.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, GreaterNominalOnDownwardMove) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 200.0);
  // Moving down: 1 < 200 + 50 = 250 → never fires the jump rule
  EXPECT_EQ(rule->evaluate("S", 1.0), EvaluationResult::NOMINAL);
}

TEST(StepDifferenceRule, PrevValueUpdatesAfterEachCall) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 50.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 10.0); // prev = 10
  rule->evaluate("S", 55.0); // nominal (45 < 50); prev = 55
  // Now: 110 - 55 = 55 > 50 → ANOMALY from the new baseline
  EXPECT_EQ(rule->evaluate("S", 110.0), EvaluationResult::ANOMALY);
}

TEST(StepDifferenceRule, WrongSensorNeitherEvaluatesNorSetsPrev) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "step_difference"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 1.0},
                         {"priority", "LOW"}});
  ASSERT_NE(rule, nullptr);
  // Wrong-sensor calls must not set has_prev_value
  rule->evaluate("OTHER", 9999.0);
  rule->evaluate("OTHER", 9999.0);
  // First call on the correct sensor is still "first evaluation" → NOMINAL
  EXPECT_EQ(rule->evaluate("S", 0.0), EvaluationResult::NOMINAL);
}

// ── StatefulRule behaviour
// ────────────────────────────────────────────────────

TEST(StatefulRule, FiresExactlyAtNthConsecutiveMeasurement) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 100.0},
                         {"priority", "HIGH"},
                         {"consecutive_measurements", 3}});
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->evaluate("S", 120.0), EvaluationResult::NOMINAL); // count=1
  EXPECT_EQ(rule->evaluate("S", 130.0), EvaluationResult::NOMINAL); // count=2
  EXPECT_EQ(rule->evaluate("S", 140.0),
            EvaluationResult::ANOMALY); // count=3 → fires
}

TEST(StatefulRule, DoesNotFireBeforeNthConsecutive) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 100.0},
                         {"priority", "HIGH"},
                         {"consecutive_measurements", 5}});
  ASSERT_NE(rule, nullptr);
  for (int i = 0; i < 4; ++i) {
    EXPECT_EQ(rule->evaluate("S", 120.0), EvaluationResult::NOMINAL)
        << "NOMINAL expected on call " << (i + 1);
  }
}

TEST(StatefulRule, FiresOnlyOncePerUninterruptedStreak) {
  // After count reaches N it keeps incrementing past N, so == N is never
  // satisfied again until a reset — the rule fires exactly once per streak.
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 100.0},
                         {"priority", "HIGH"},
                         {"consecutive_measurements", 3}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 110.0); // count=1
  rule->evaluate("S", 110.0); // count=2
  EXPECT_EQ(rule->evaluate("S", 110.0),
            EvaluationResult::ANOMALY); // count=3 fires
  EXPECT_EQ(rule->evaluate("S", 110.0), EvaluationResult::NOMINAL); // count=4
  EXPECT_EQ(rule->evaluate("S", 110.0), EvaluationResult::NOMINAL); // count=5
}

TEST(StatefulRule, ResetsCountWhenThresholdNotMet) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 100.0},
                         {"priority", "HIGH"},
                         {"consecutive_measurements", 3}});
  ASSERT_NE(rule, nullptr);
  rule->evaluate("S", 120.0); // count=1
  rule->evaluate("S", 130.0); // count=2
  rule->evaluate("S", 50.0);  // below threshold: count resets to 0
  // Fresh streak required — must accumulate 3 consecutive again
  EXPECT_EQ(rule->evaluate("S", 120.0), EvaluationResult::NOMINAL); // count=1
  EXPECT_EQ(rule->evaluate("S", 120.0), EvaluationResult::NOMINAL); // count=2
  EXPECT_EQ(rule->evaluate("S", 120.0), EvaluationResult::ANOMALY); // count=3
}

TEST(StatefulRule, LessOperatorFiresWhenNConsecutivelyBelowThreshold) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", "<"},
                         {"value", 50.0},
                         {"priority", "MEDIUM"},
                         {"consecutive_measurements", 2}});
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->evaluate("S", 30.0), EvaluationResult::NOMINAL); // count=1
  EXPECT_EQ(rule->evaluate("S", 40.0), EvaluationResult::ANOMALY); // count=2
}

TEST(StatefulRule, ConsecutiveOfOneFiresOnFirstViolation) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 100.0},
                         {"priority", "HIGH"},
                         {"consecutive_measurements", 1}});
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->evaluate("S", 101.0), EvaluationResult::ANOMALY);
}

TEST(StatefulRule, WrongSensorIsNominalAndCountUnchanged) {
  auto rule = parse_one({{"rule_id", "R1"},
                         {"type", "stateful"},
                         {"sensor_id", "S"},
                         {"operator", ">"},
                         {"value", 100.0},
                         {"priority", "HIGH"},
                         {"consecutive_measurements", 1}});
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->evaluate("OTHER", 9999.0), EvaluationResult::NOMINAL);
}
