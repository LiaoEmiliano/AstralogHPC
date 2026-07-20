#include "astralog_input.hpp"
#include "astralog_pipeline.hpp"
#include "astralog_rules.hpp"
#include "test_paths.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

using astralog::EvaluationResult;
using astralog::data::Measurement;
using astralog::data::MeasurementBatch;
using astralog::data::TimestampAnomalyRecord;
using astralog::input::CsvFileSource;
using astralog::pipeline::BatchPipe;
using astralog::pipeline::RuleEvaluationFilter;
using astralog::pipeline::SequentialPipeline;
using astralog::rules::Rule;
using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

std::shared_ptr<Rule> parse_rule(const json &j,
                                 std::vector<std::shared_ptr<Rule>> &ctx) {
  return Rule::from_json(j, ctx);
}

} // namespace

TEST(TimestampEvaluation, AggregatesSensorsForNominalTimestamp) {
  std::vector<std::shared_ptr<Rule>> ctx;
  RuleEvaluationFilter evaluator;
  evaluator.add_rule(parse_rule({{"rule_id", "R1"},
                                 {"type", "simple"},
                                 {"sensor_id", "TEMP-01"},
                                 {"operator", ">"},
                                 {"value", 50.0},
                                 {"priority", "MEDIUM"}},
                                ctx));

  MeasurementBatch batch(4);
  batch.add(Measurement{"2025-11-15T12:00:00Z", "TEMP-01", 25.5, "HIGH"});
  batch.add(Measurement{"2025-11-15T12:00:00Z", "PRES-01", 101.3, "HIGH"});
  batch.add(Measurement{"2025-11-15T12:00:00Z", "VOLT-MAIN", 24.1, "HIGH"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);
  EXPECT_EQ(outcomes[0].anomalies.size(), 0u);
  ASSERT_EQ(outcomes[0].sensors.size(), 3u);
}

TEST(TimestampEvaluation, SplitsViolatingAndNominalSensorsWithinTimestamp) {
  std::vector<std::shared_ptr<Rule>> ctx;
  RuleEvaluationFilter evaluator;
  evaluator.add_rule(parse_rule({{"rule_id", "R1"},
                                 {"type", "simple"},
                                 {"sensor_id", "TEMP-01"},
                                 {"operator", ">"},
                                 {"value", 50.0},
                                 {"priority", "MEDIUM"}},
                                ctx));

  MeasurementBatch batch(2);
  batch.add(Measurement{"2025-11-15T12:00:05Z", "TEMP-01", 51.2, "HIGH"});
  batch.add(Measurement{"2025-11-15T12:00:05Z", "PRES-01", 98.0, "HIGH"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);
  ASSERT_EQ(outcomes[0].anomalies.size(), 1u);
  EXPECT_EQ(outcomes[0].anomalies[0].rule_id, "R1");
  EXPECT_EQ(outcomes[0].anomalies[0].priority, "MEDIUM");
  EXPECT_EQ(outcomes[0].anomalies[0].sensor_ids,
            std::vector<std::string>({"TEMP-01"}));
  ASSERT_EQ(outcomes[0].nominal_sensors.size(), 1u);
  EXPECT_EQ(outcomes[0].nominal_sensors[0].first, "PRES-01");
  EXPECT_DOUBLE_EQ(outcomes[0].nominal_sensors[0].second, 98.0);
}

TEST(TimestampEvaluation, EvaluatesCorrelationAcrossSensors) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_rule({{"rule_id", "R1"},
                            {"type", "simple"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "MEDIUM"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R2"},
                            {"type", "simple"},
                            {"sensor_id", "PRES-01"},
                            {"operator", "<"},
                            {"value", 100.0},
                            {"priority", "LOW"}},
                           ctx));

  RuleEvaluationFilter evaluator;
  evaluator.add_rule(ctx[0]);
  evaluator.add_rule(ctx[1]);
  evaluator.add_rule(parse_rule({{"rule_id", "R4"},
                                 {"type", "correlation"},
                                 {"logic", "AND"},
                                 {"conditions", json{"R1", "R2"}},
                                 {"priority", "HIGH"}},
                                ctx));

  MeasurementBatch batch(2);
  batch.add(Measurement{"2025-11-15T12:00:05Z", "TEMP-01", 51.2, "HIGH"});
  batch.add(Measurement{"2025-11-15T12:00:05Z", "PRES-01", 98.0, "HIGH"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);
  ASSERT_GE(outcomes[0].anomalies.size(), 2u);

  bool saw_r1 = false;
  bool saw_r4 = false;
  for (const auto &alarm : outcomes[0].anomalies) {
    if (alarm.rule_id == "R1") {
      saw_r1 = true;
      EXPECT_EQ(alarm.sensor_ids, std::vector<std::string>({"TEMP-01"}));
    }
    if (alarm.rule_id == "R4") {
      saw_r4 = true;
      EXPECT_EQ(alarm.sensor_ids,
                (std::vector<std::string>{"TEMP-01", "PRES-01"}));
      EXPECT_EQ(alarm.values.size(), 2u);
    }
  }
  EXPECT_TRUE(saw_r1);
  EXPECT_TRUE(saw_r4);
}

TEST(TimestampEvaluation, CorrelationAlarmListsViolatedParentsOnly) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_rule({{"rule_id", "R1"},
                            {"type", "simple"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "MEDIUM"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R2"},
                            {"type", "simple"},
                            {"sensor_id", "PRES-01"},
                            {"operator", "<"},
                            {"value", 10.0},
                            {"priority", "LOW"}},
                           ctx));

  RuleEvaluationFilter evaluator;
  evaluator.add_rule(ctx[0]);
  evaluator.add_rule(ctx[1]);
  evaluator.add_rule(parse_rule({{"rule_id", "R5"},
                                 {"type", "correlation"},
                                 {"logic", "OR"},
                                 {"conditions", json{"R1", "R2"}},
                                 {"priority", "HIGH"}},
                                ctx));

  MeasurementBatch batch(2);
  batch.add(Measurement{"2025-11-15T12:00:05Z", "TEMP-01", 51.2, "HIGH"});
  batch.add(Measurement{"2025-11-15T12:00:05Z", "PRES-01", 98.0, "HIGH"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);

  const TimestampAnomalyRecord *r5 = nullptr;
  for (const auto &alarm : outcomes[0].anomalies) {
    if (alarm.rule_id == "R5") {
      r5 = &alarm;
    }
  }
  ASSERT_NE(r5, nullptr);
  EXPECT_EQ(r5->sensor_ids, std::vector<std::string>({"TEMP-01"}));
  ASSERT_EQ(r5->values.size(), 1u);
  EXPECT_DOUBLE_EQ(r5->values[0], 51.2);
}

TEST(TimestampEvaluation, EvaluatesDistinctTimestampsSeparately) {
  std::vector<std::shared_ptr<Rule>> ctx;
  RuleEvaluationFilter evaluator;
  evaluator.add_rule(parse_rule({{"rule_id", "R1"},
                                 {"type", "simple"},
                                 {"sensor_id", "TEMP-01"},
                                 {"operator", ">"},
                                 {"value", 50.0},
                                 {"priority", "MEDIUM"}},
                                ctx));

  MeasurementBatch batch(2);
  batch.add(Measurement{"2025-11-15T12:00:00Z", "TEMP-01", 25.5, "HIGH"});
  batch.add(Measurement{"2025-11-15T12:00:05Z", "TEMP-01", 51.2, "HIGH"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 2u);
  EXPECT_EQ(outcomes[0].anomalies.size(), 0u);
  ASSERT_EQ(outcomes[0].sensors.size(), 1u);
  ASSERT_EQ(outcomes[1].anomalies.size(), 1u);
}

// ── BatchPipe ────────────────────────────────────────────────────────────────

TEST(BatchPipeTest, TryAddReturnsTrueForSameTimestamp) {
  BatchPipe pipe;
  EXPECT_TRUE(
      pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-1", 1.0, "LOW"}));
  EXPECT_TRUE(
      pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-2", 2.0, "LOW"}));
}

TEST(BatchPipeTest, TryAddReturnsFalseOnTimestampChange) {
  BatchPipe pipe;
  pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-1", 1.0, "LOW"});
  EXPECT_FALSE(
      pipe.try_add(Measurement{"2026-01-01T00:00:02Z", "S-1", 2.0, "LOW"}));
}

TEST(BatchPipeTest, FlushReturnsBatchAndResets) {
  BatchPipe pipe;
  pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-1", 1.0, "LOW"});
  pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-2", 2.0, "LOW"});

  auto batch = pipe.flush();
  EXPECT_EQ(batch.size(), 2u);
  EXPECT_EQ(pipe.has_pending(), false);
  ASSERT_EQ(batch.sensor_ids().size(), 2u);
  EXPECT_EQ(batch.sensor_ids()[0], "S-1");
  EXPECT_EQ(batch.sensor_ids()[1], "S-2");
}

TEST(BatchPipeTest, HasPendingReflectsState) {
  BatchPipe pipe;
  EXPECT_FALSE(pipe.has_pending());
  pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-1", 1.0, "LOW"});
  EXPECT_TRUE(pipe.has_pending());
  pipe.flush();
  EXPECT_FALSE(pipe.has_pending());
}

TEST(BatchPipeTest, TryAddSucceedsOnFreshBatchAfterFlush) {
  BatchPipe pipe;
  pipe.try_add(Measurement{"2026-01-01T00:00:01Z", "S-1", 1.0, "LOW"});
  pipe.flush();
  EXPECT_TRUE(
      pipe.try_add(Measurement{"2026-01-01T00:00:02Z", "S-2", 2.0, "LOW"}));
  EXPECT_TRUE(pipe.has_pending());
}

// ── CorrelationRule completeness
// ──────────────────────────────────────────────

TEST(TimestampEvaluation, AndOnlyOneParentFiresIsNominalForCorrelation) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_rule({{"rule_id", "R1"},
                            {"type", "simple"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "LOW"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R2"},
                            {"type", "simple"},
                            {"sensor_id", "PRES-01"},
                            {"operator", ">"},
                            {"value", 200.0},
                            {"priority", "LOW"}},
                           ctx));
  RuleEvaluationFilter evaluator;
  evaluator.add_rule(ctx[0]);
  evaluator.add_rule(ctx[1]);
  evaluator.add_rule(parse_rule({{"rule_id", "RC"},
                                 {"type", "correlation"},
                                 {"logic", "AND"},
                                 {"conditions", json{"R1", "R2"}},
                                 {"priority", "HIGH"}},
                                ctx));

  MeasurementBatch batch(2);
  // R1 fires (60 > 50), R2 does not (100 < 200) → AND must not fire
  batch.add(Measurement{"2026-01-01T00:00:01Z", "TEMP-01", 60.0, "LOW"});
  batch.add(Measurement{"2026-01-01T00:00:01Z", "PRES-01", 100.0, "LOW"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);
  for (const auto &a : outcomes[0].anomalies) {
    EXPECT_NE(a.rule_id, "RC");
  }
}

TEST(TimestampEvaluation, OrNeitherParentFiresIsNominal) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_rule({{"rule_id", "R1"},
                            {"type", "simple"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 200.0},
                            {"priority", "LOW"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R2"},
                            {"type", "simple"},
                            {"sensor_id", "PRES-01"},
                            {"operator", ">"},
                            {"value", 200.0},
                            {"priority", "LOW"}},
                           ctx));
  RuleEvaluationFilter evaluator;
  evaluator.add_rule(ctx[0]);
  evaluator.add_rule(ctx[1]);
  evaluator.add_rule(parse_rule({{"rule_id", "RC"},
                                 {"type", "correlation"},
                                 {"logic", "OR"},
                                 {"conditions", json{"R1", "R2"}},
                                 {"priority", "HIGH"}},
                                ctx));

  MeasurementBatch batch(2);
  batch.add(Measurement{"2026-01-01T00:00:01Z", "TEMP-01", 50.0, "LOW"});
  batch.add(Measurement{"2026-01-01T00:00:01Z", "PRES-01", 50.0, "LOW"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);
  EXPECT_EQ(outcomes[0].anomalies.size(), 0u);
}

TEST(TimestampEvaluation, OrBothParentsFireListsBothSensorsInRecord) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_rule({{"rule_id", "R1"},
                            {"type", "simple"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "LOW"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R2"},
                            {"type", "simple"},
                            {"sensor_id", "PRES-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "LOW"}},
                           ctx));
  RuleEvaluationFilter evaluator;
  evaluator.add_rule(ctx[0]);
  evaluator.add_rule(ctx[1]);
  evaluator.add_rule(parse_rule({{"rule_id", "RC"},
                                 {"type", "correlation"},
                                 {"logic", "OR"},
                                 {"conditions", json{"R1", "R2"}},
                                 {"priority", "HIGH"}},
                                ctx));

  MeasurementBatch batch(2);
  batch.add(Measurement{"2026-01-01T00:00:01Z", "TEMP-01", 60.0, "LOW"});
  batch.add(Measurement{"2026-01-01T00:00:01Z", "PRES-01", 60.0, "LOW"});

  const auto outcomes = evaluator.evaluate_sequential(batch);
  ASSERT_EQ(outcomes.size(), 1u);
  const TimestampAnomalyRecord *rc = nullptr;
  for (const auto &a : outcomes[0].anomalies) {
    if (a.rule_id == "RC")
      rc = &a;
  }
  ASSERT_NE(rc, nullptr);
  EXPECT_EQ(rc->sensor_ids.size(), 2u);
}

// ── evaluate_parallel ≡ evaluate_sequential
// ───────────────────────────────────

namespace {

// Mixed rule set covering all four types; built fresh per evaluator so that
// each evaluator owns independent stateful rule objects.
void add_mixed_rules(RuleEvaluationFilter &evaluator) {
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(parse_rule({{"rule_id", "R1"},
                            {"type", "simple"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "MEDIUM"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R2"},
                            {"type", "step_difference"},
                            {"sensor_id", "PRES-01"},
                            {"operator", ">"},
                            {"value", 10.0},
                            {"priority", "LOW"}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R3"},
                            {"type", "stateful"},
                            {"sensor_id", "TEMP-01"},
                            {"operator", ">"},
                            {"value", 50.0},
                            {"priority", "HIGH"},
                            {"consecutive_measurements", 3}},
                           ctx));
  ctx.push_back(parse_rule({{"rule_id", "R4"},
                            {"type", "correlation"},
                            {"logic", "AND"},
                            {"conditions", json{"R1", "R2"}},
                            {"priority", "HIGH"}},
                           ctx));
  for (auto &r : ctx) {
    evaluator.add_rule(r);
  }
}

// Deterministic multi-timestamp batch whose values repeatedly cross the rule
// thresholds, exercising stateful resets and correlation firings.
MeasurementBatch make_wavy_batch(int n_timestamps) {
  MeasurementBatch batch(static_cast<size_t>(n_timestamps) * 2);
  for (int t = 0; t < n_timestamps; ++t) {
    char ts[32];
    std::snprintf(ts, sizeof(ts), "2026-01-01T%02d:%02d:%02dZ", t / 3600,
                  (t / 60) % 60, t % 60);
    const double temp = 40.0 + 5.0 * static_cast<double>((t % 7) - 1);
    const double pres = 100.0 + 6.0 * static_cast<double>(t % 5);
    batch.add(Measurement{ts, "TEMP-01", temp, "MEDIUM"});
    batch.add(Measurement{ts, "PRES-01", pres, "MEDIUM"});
  }
  return batch;
}

void expect_same_outcomes(
    const std::vector<astralog::data::TimestampEvaluationOutcome> &seq,
    const std::vector<astralog::data::TimestampEvaluationOutcome> &par) {
  ASSERT_EQ(seq.size(), par.size());
  for (size_t i = 0; i < seq.size(); ++i) {
    EXPECT_EQ(seq[i].timestamp, par[i].timestamp);
    EXPECT_EQ(seq[i].sensors, par[i].sensors);
    EXPECT_EQ(seq[i].nominal_sensors, par[i].nominal_sensors);
    ASSERT_EQ(seq[i].anomalies.size(), par[i].anomalies.size())
        << "at timestamp " << seq[i].timestamp;
    for (size_t a = 0; a < seq[i].anomalies.size(); ++a) {
      EXPECT_EQ(seq[i].anomalies[a].rule_id, par[i].anomalies[a].rule_id);
      EXPECT_EQ(seq[i].anomalies[a].priority, par[i].anomalies[a].priority);
      EXPECT_EQ(seq[i].anomalies[a].sensor_ids, par[i].anomalies[a].sensor_ids);
      EXPECT_EQ(seq[i].anomalies[a].values, par[i].anomalies[a].values);
    }
  }
}

} // namespace

TEST(ParallelEvaluation, MatchesSequentialOnMixedRules) {
  RuleEvaluationFilter seq_eval, par_eval;
  add_mixed_rules(seq_eval);
  add_mixed_rules(par_eval);

  const auto batch = make_wavy_batch(200);
  const auto seq = seq_eval.evaluate_sequential(batch);
  const auto par = par_eval.evaluate_parallel(batch);

  ASSERT_GT(seq.size(), 0u);
  expect_same_outcomes(seq, par);
}

TEST(ParallelEvaluation, RespectsDispatchedTimestamps) {
  RuleEvaluationFilter seq_eval, par_eval;
  add_mixed_rules(seq_eval);
  add_mixed_rules(par_eval);

  const auto batch = make_wavy_batch(10);
  const std::unordered_set<std::string> dispatched = {batch.timestamps()[0]};

  const auto seq = seq_eval.evaluate_sequential(batch, &dispatched);
  const auto par = par_eval.evaluate_parallel(batch, &dispatched);

  ASSERT_EQ(par.size(), 9u);
  expect_same_outcomes(seq, par);
}

// ── SequentialPipeline end-to-end
// ─────────────────────────────────────────────

namespace {

std::string sp_read(const fs::path &p) {
  if (!fs::exists(p))
    return "";
  std::ifstream in(p);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

int sp_count_lines(const fs::path &p) {
  if (!fs::exists(p))
    return 0;
  std::ifstream in(p);
  int n = 0;
  std::string line;
  while (std::getline(in, line))
    ++n;
  return n;
}

} // namespace

class SequentialPipelineTest : public ::testing::Test {
protected:
  fs::path csv_out, log_out;
  std::unique_ptr<SequentialPipeline> pipe;

  void SetUp() override {
    const std::string n =
        ::testing::UnitTest::GetInstance()->current_test_info()->name();
    auto base = fs::temp_directory_path();
    csv_out = base / ("astralog_sp_" + n + ".csv");
    log_out = base / ("astralog_sp_" + n + ".log");
    fs::remove(csv_out);
    fs::remove(log_out);
    pipe = std::make_unique<SequentialPipeline>();
    pipe->initialize("", "", csv_out.string(), log_out.string());
  }

  void TearDown() override {
    fs::remove(csv_out);
    fs::remove(log_out);
  }

  // Add a single simple rule directly to the pipeline.
  void add_simple_rule(const std::string &sensor, char op, double threshold,
                       const std::string &id = "R1") {
    std::vector<std::shared_ptr<Rule>> ctx;
    pipe->add_rule(Rule::from_json({{"rule_id", id},
                                    {"type", "simple"},
                                    {"sensor_id", sensor},
                                    {"operator", std::string(1, op)},
                                    {"value", threshold},
                                    {"priority", "HIGH"}},
                                   ctx));
  }

  // Add a stateful rule directly to the pipeline.
  void add_stateful_rule(const std::string &sensor, char op, double threshold,
                         int n, const std::string &id = "R1") {
    std::vector<std::shared_ptr<Rule>> ctx;
    pipe->add_rule(Rule::from_json({{"rule_id", id},
                                    {"type", "stateful"},
                                    {"sensor_id", sensor},
                                    {"operator", std::string(1, op)},
                                    {"value", threshold},
                                    {"priority", "HIGH"},
                                    {"consecutive_measurements", n}},
                                   ctx));
  }

  // Feed a single-sensor JSON packet directly.
  void feed(const std::string &ts, const std::string &sid, double v) {
    pipe->process_packet(json{{"timestamp", ts},
                              {"sensor_id", sid},
                              {"value", v},
                              {"priority", "MEDIUM"}}
                             .dump());
  }
};

TEST_F(SequentialPipelineTest, NominalTimestampWritesToCsvOnly) {
  add_simple_rule("TEMP-01", '>', 100.0); // threshold far above value
  feed("2026-01-01T00:00:01Z", "TEMP-01", 30.0);
  pipe->flush();

  EXPECT_GT(sp_count_lines(csv_out), 0);
  EXPECT_EQ(sp_count_lines(log_out), 0);
  EXPECT_NE(sp_read(csv_out).find("NOMINAL"), std::string::npos);
}

TEST_F(SequentialPipelineTest, AnomalousTimestampWritesToLogOnly) {
  add_simple_rule("TEMP-01", '>', 100.0);
  feed("2026-01-01T00:00:01Z", "TEMP-01", 150.0); // 150 > 100 → fires
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 0);
  EXPECT_GT(sp_count_lines(log_out), 0);
  EXPECT_NE(sp_read(log_out).find("R1"), std::string::npos);
}

TEST_F(SequentialPipelineTest, SplitTimestampWritesNominalAndAlarmLines) {
  add_simple_rule("TEMP-01", '>', 100.0);
  feed("2026-01-01T00:00:01Z", "TEMP-01", 150.0);
  feed("2026-01-01T00:00:01Z", "PRES-01", 98.0);
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 1);
  EXPECT_EQ(sp_count_lines(log_out), 1);
  EXPECT_NE(sp_read(csv_out).find("PRES-01"), std::string::npos);
  EXPECT_NE(sp_read(log_out).find("TEMP-01"), std::string::npos);
}

TEST_F(SequentialPipelineTest, FlushProcessesLastPendingBatch) {
  // Without flush, the last batch is held in BatchPipe and never evaluated.
  add_simple_rule("TEMP-01", '>', 100.0);
  feed("2026-01-01T00:00:01Z", "TEMP-01", 30.0);
  // Do NOT trigger a second timestamp — only flush() will dispatch this batch.
  pipe->flush();

  EXPECT_GT(sp_count_lines(csv_out), 0);
}

TEST_F(SequentialPipelineTest, MultipleTimestampsEachEvaluatedOnce) {
  add_simple_rule("TEMP-01", '>', 100.0);
  // T1 nominal, T2 anomalous, T3 nominal
  feed("2026-01-01T00:00:01Z", "TEMP-01", 30.0);
  feed("2026-01-01T00:00:02Z", "TEMP-01", 150.0);
  feed("2026-01-01T00:00:03Z", "TEMP-01", 30.0);
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 2); // T1 and T3
  EXPECT_EQ(sp_count_lines(log_out), 1); // T2 only
}

TEST_F(SequentialPipelineTest, StatefulStateCarriedAcrossTimestamps) {
  // Stateful rule fires at the 3rd consecutive reading above threshold.
  add_stateful_rule("TEMP-01", '>', 100.0, 3);

  feed("2026-01-01T00:00:01Z", "TEMP-01", 120.0); // count=1 → NOMINAL
  feed("2026-01-01T00:00:02Z", "TEMP-01", 130.0); // count=2 → NOMINAL
  feed("2026-01-01T00:00:03Z", "TEMP-01", 140.0); // count=3 → ANOMALY
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 2); // T1, T2
  EXPECT_EQ(sp_count_lines(log_out), 1); // T3
}

TEST_F(SequentialPipelineTest, MalformedPacketsAreSkippedSilently) {
  add_simple_rule("TEMP-01", '>', 100.0);
  // Invalid JSON, missing fields, bad priority — all must be dropped.
  pipe->process_packet("not json at all");
  pipe->process_packet(json{{"timestamp", "2026-01-01T00:00:01Z"},
                            {"value", 30.0},
                            {"priority", "MEDIUM"}}
                           .dump()); // missing sensor_id
  pipe->process_packet(json{{"timestamp", "2026-01-01T00:00:01Z"},
                            {"sensor_id", "TEMP-01"},
                            {"value", 30.0},
                            {"priority", "URGENT"}}
                           .dump()); // bad priority
  // One valid packet — should produce one nominal line
  feed("2026-01-01T00:00:02Z", "TEMP-01", 30.0);
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 1);
  EXPECT_EQ(sp_count_lines(log_out), 0);
}

// ── SequentialPipeline CSV fixture tests
// ──────────────────────────────────────

class SequentialPipelineCsvTest : public SequentialPipelineTest {};

TEST_F(SequentialPipelineCsvTest, NominalCsvProducesValidDataAndNoAlarms) {
  // nominal.csv: TEMP-01 ≈30, PRES-01 ≈50; threshold 100 → always NOMINAL
  add_simple_rule("TEMP-01", '>', 100.0);

  CsvFileSource src(astralog::test::test_data_file("nominal.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 2); // two timestamps
  EXPECT_EQ(sp_count_lines(log_out), 0);
}

TEST_F(SequentialPipelineCsvTest, SimpleAlarmCsvFirstNominalSecondAnomalous) {
  // simple_alarm.csv: T1=30 (nominal), T2=150 (> 100 → alarm)
  add_simple_rule("TEMP-01", '>', 100.0);

  CsvFileSource src(astralog::test::test_data_file("simple_alarm.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 1);
  EXPECT_EQ(sp_count_lines(log_out), 1);
  EXPECT_NE(sp_read(log_out).find("TEMP-01"), std::string::npos);
}

TEST_F(SequentialPipelineCsvTest, StepJumpUpCsvOnlyThirdTimestampIsAnomalous) {
  // step_jump_up.csv: 10 → 55 → 200; step_diff > 50
  // T1: first call → NOMINAL; T2: jump 45 < 50 → NOMINAL; T3: jump 145 > 50 →
  // ANOMALY
  std::vector<std::shared_ptr<Rule>> ctx;
  pipe->add_rule(Rule::from_json({{"rule_id", "R1"},
                                  {"type", "step_difference"},
                                  {"sensor_id", "TEMP-01"},
                                  {"operator", ">"},
                                  {"value", 50.0},
                                  {"priority", "HIGH"}},
                                 ctx));

  CsvFileSource src(astralog::test::test_data_file("step_jump_up.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 2); // T1, T2 nominal
  EXPECT_EQ(sp_count_lines(log_out), 1); // T3 anomalous
}

TEST_F(SequentialPipelineCsvTest,
       StepDropDownCsvOnlyThirdTimestampIsAnomalous) {
  // step_drop_down.csv: 200 → 160 → 10; step_diff < 50
  // T1: first → NOMINAL; T2: drop 40 < 50 → NOMINAL; T3: drop 150 > 50 →
  // ANOMALY
  std::vector<std::shared_ptr<Rule>> ctx;
  pipe->add_rule(Rule::from_json({{"rule_id", "R1"},
                                  {"type", "step_difference"},
                                  {"sensor_id", "TEMP-01"},
                                  {"operator", "<"},
                                  {"value", 50.0},
                                  {"priority", "HIGH"}},
                                 ctx));

  CsvFileSource src(astralog::test::test_data_file("step_drop_down.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  EXPECT_EQ(sp_count_lines(csv_out), 2);
  EXPECT_EQ(sp_count_lines(log_out), 1);
}

TEST_F(SequentialPipelineCsvTest, StatefulBuildupCsvFiresOnlyAtThirdAbove) {
  // stateful_buildup.csv: 30, 120, 130, 140, 150; stateful > 100, consecutive=3
  // T1: below (count=0); T2: count=1; T3: count=2; T4: count=3 ALARM; T5:
  // count=4
  add_stateful_rule("TEMP-01", '>', 100.0, 3);

  CsvFileSource src(astralog::test::test_data_file("stateful_buildup.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  EXPECT_EQ(sp_count_lines(log_out), 1); // only T4 fires
  EXPECT_EQ(sp_count_lines(csv_out), 4); // T1, T2, T3, T5 nominal
}

TEST_F(SequentialPipelineCsvTest, MalformedRowsCsvOnlyValidRowsEvaluated) {
  // malformed_rows.csv: 6 data rows, 4 invalid (ERR value, empty sid,
  // bad timestamp, invalid priority) — only T1/TEMP-01 and T2/TEMP-01 are
  // valid.
  add_simple_rule("TEMP-01", '>', 100.0);

  CsvFileSource src(astralog::test::test_data_file("malformed_rows.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  // Both valid timestamps have TEMP-01 = 30/31, well below 100 → NOMINAL
  EXPECT_EQ(sp_count_lines(csv_out), 2);
  EXPECT_EQ(sp_count_lines(log_out), 0);
}

TEST_F(SequentialPipelineCsvTest,
       CorrelationAndCsvFiresOnlyWhenBothParentsViolated) {
  // correlation_and.csv:
  //   T1: TEMP-01=60, PRES-01=90 → R1(>50) AND R2(>80) both fire → RC fires
  //   T2: TEMP-01=60, PRES-01=30 → only R1 fires → RC does NOT fire
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(Rule::from_json({{"rule_id", "R1"},
                                 {"type", "simple"},
                                 {"sensor_id", "TEMP-01"},
                                 {"operator", ">"},
                                 {"value", 50.0},
                                 {"priority", "LOW"}},
                                ctx));
  ctx.push_back(Rule::from_json({{"rule_id", "R2"},
                                 {"type", "simple"},
                                 {"sensor_id", "PRES-01"},
                                 {"operator", ">"},
                                 {"value", 80.0},
                                 {"priority", "LOW"}},
                                ctx));
  auto rc = Rule::from_json({{"rule_id", "RC"},
                             {"type", "correlation"},
                             {"logic", "AND"},
                             {"conditions", json{"R1", "R2"}},
                             {"priority", "HIGH"}},
                            ctx);
  pipe->add_rule(ctx[0]);
  pipe->add_rule(ctx[1]);
  pipe->add_rule(rc);

  CsvFileSource src(astralog::test::test_data_file("correlation_and.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  const std::string log = sp_read(log_out);
  // RC must appear in T1 alarms
  EXPECT_NE(log.find("RC"), std::string::npos);
  // T2 must not contain RC (R2 does not fire, AND cannot be satisfied)
  size_t t2_pos = log.find("2026-01-01T00:00:02Z");
  if (t2_pos != std::string::npos) {
    EXPECT_EQ(log.find("RC", t2_pos), std::string::npos);
  }
  // T1: both sensors violated → no CSV. T2: only PRES-01 is nominal.
  EXPECT_EQ(sp_count_lines(csv_out), 1);
  EXPECT_NE(sp_read(csv_out).find("PRES-01:30"), std::string::npos);
}

TEST_F(SequentialPipelineCsvTest,
       CorrelationOrCsvFiresWhenEitherParentViolated) {
  // correlation_or.csv:
  //   T1: TEMP-01=30, PRES-01=30 → neither R1(>50) nor R2(>80) → T1 NOMINAL
  //   T2: TEMP-01=60, PRES-01=30 → R1 fires → RC(OR) fires
  std::vector<std::shared_ptr<Rule>> ctx;
  ctx.push_back(Rule::from_json({{"rule_id", "R1"},
                                 {"type", "simple"},
                                 {"sensor_id", "TEMP-01"},
                                 {"operator", ">"},
                                 {"value", 50.0},
                                 {"priority", "LOW"}},
                                ctx));
  ctx.push_back(Rule::from_json({{"rule_id", "R2"},
                                 {"type", "simple"},
                                 {"sensor_id", "PRES-01"},
                                 {"operator", ">"},
                                 {"value", 80.0},
                                 {"priority", "LOW"}},
                                ctx));
  auto rc = Rule::from_json({{"rule_id", "RC"},
                             {"type", "correlation"},
                             {"logic", "OR"},
                             {"conditions", json{"R1", "R2"}},
                             {"priority", "HIGH"}},
                            ctx);
  pipe->add_rule(ctx[0]);
  pipe->add_rule(ctx[1]);
  pipe->add_rule(rc);

  CsvFileSource src(astralog::test::test_data_file("correlation_or.csv"));
  src.for_each([&](const std::string &pkt) { pipe->process_packet(pkt); });
  pipe->flush();

  // T1: both sensors nominal. T2: TEMP violates (R1 + RC), PRES-01 still
  // nominal.
  EXPECT_EQ(sp_count_lines(csv_out), 2);
  const std::string csv = sp_read(csv_out);
  EXPECT_NE(csv.find("2026-01-01T00:00:01Z"), std::string::npos);
  EXPECT_NE(csv.find("2026-01-01T00:00:02Z"), std::string::npos);
  EXPECT_NE(csv.find("PRES-01:30"), std::string::npos);
  EXPECT_GT(sp_count_lines(log_out), 0); // T2 has at least R1 + RC
  EXPECT_NE(sp_read(log_out).find("RC"), std::string::npos);
}
