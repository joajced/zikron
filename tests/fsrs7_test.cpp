#include <gtest/gtest.h>
#include <zikron/scheduling/Fsrs7.hpp>

namespace {

using namespace zikron::scheduling;

TEST(Fsrs7, FirstReviewMatchesUpstreamReferenceExamples) {
  // fsrs-rs src/inference.rs next_states doctest, 34-weight FSRS-7 defaults.
  // Upstream examples use single precision; double arithmetic can differ slightly.
  const std::array<MemoryState, 4> expected{{
    {0.1104, 0.08832, 6.1686}, {2.2395, 1.7916001, 5.261278},
    {3.9221, 3.13768, 3.5307243}, {11.7841, 9.427279, 1.0}
  }};
  const std::array intervals{3.8275626e-5, 0.5974598, 4.7777247, 53.869392};
  const Fsrs7 fsrs;
  for (std::size_t i{0}; i < expected.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto result = fsrs.calculateOutcome(std::nullopt, 0.0, grade);
    EXPECT_NEAR(result.memoryState.s_long, expected.at(i).s_long, 1e-6);
    EXPECT_NEAR(result.memoryState.s_short, expected.at(i).s_short, 2e-6);
    EXPECT_NEAR(result.memoryState.d, expected.at(i).d, 1e-6);
    EXPECT_NEAR(result.interval, intervals.at(i), std::max(1e-8, intervals.at(i) * 1e-4));
    EXPECT_NEAR(fsrs.calculateRetrievability(result.memoryState, result.interval), 0.9, 1e-6);
  }
}

TEST(Fsrs7, CurveMatchesHighPrecisionEquationValues) {
  // Independently evaluated FSRS-7 equations using 50-digit decimal arithmetic.
  const Fsrs7 fsrs;
  const MemoryState state{10, 2, 5};
  const std::array times{0.0, 0.01, 0.25, 7.0, 30.0};
  const std::array expected{0.99999, 0.9769494058, 0.9638661203, 0.9195176343, 0.8574372458};
  for (std::size_t i{0}; i < times.size(); ++i) {
    EXPECT_NEAR(fsrs.calculateRetrievability(state, times.at(i)), expected.at(i), 2e-7);
  }
}

TEST(Fsrs7, ReviewUpdatesMatchHighPrecisionEquationValues) {
  const Fsrs7 fsrs;
  const MemoryState state{10, 2, 5};
  // Each grade starts from the SAME old state, after one quarter of a day.
  const std::array<MemoryState, 4> expected{{
    {2.3252096604, 0.1645197333, 9.2596492334},
    {13.1764673475, 48.7870703351, 6.9766850017},
    {14.9647817248, 77.9283841855, 4.9523000017},
    {14.9647817248, 84.5265607712, 2.9279150017}
  }};
  for (std::size_t i{0}; i < expected.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto result = fsrs.calculateOutcome(state, 0.25, grade);
    EXPECT_NEAR(result.memoryState.s_long, expected.at(i).s_long, 1e-5);
    EXPECT_NEAR(result.memoryState.s_short, expected.at(i).s_short, 3e-5);
    EXPECT_NEAR(result.memoryState.d, expected.at(i).d, 2e-6);
    EXPECT_NEAR(fsrs.calculateRetrievability(result.memoryState, result.interval), 0.9, 1e-6);
    EXPECT_DOUBLE_EQ(fsrs.calculateInterval(result.memoryState), result.interval);
  }
}

TEST(Fsrs7, FastTraceUsesItsOwnRecallAndIsCappedOnlyOnLapse) {
  const Fsrs7 fsrs;
  const MemoryState state{10, 2, 5};
  const auto success = fsrs.nextState(state, 0.25, Grade::Good);
  EXPECT_GT(success.s_short, success.s_long); // No permanent short/long ordering.
  const auto lapse = fsrs.nextState(state, 0.25, Grade::Again);
  EXPECT_LE(lapse.s_short, 0.8 * lapse.s_long);
  EXPECT_LE(lapse.s_short, state.s_short);
  EXPECT_LE(lapse.s_long, state.s_long);
  const auto capped = fsrs.nextState({0.1, 100.0, 5.0}, 1.0, Grade::Again);
  EXPECT_NEAR(capped.s_short, 0.8 * capped.s_long, 1e-7);
}

TEST(Fsrs7, SupportsZeroAndFractionalDayReviewsWithoutMutatingInput) {
  const Fsrs7 fsrs;
  const auto state = fsrs.initialState(Grade::Good);
  const auto immediate = fsrs.calculateOutcome(state, 0.0, Grade::Good);
  const auto later = fsrs.calculateOutcome(state, 0.25, Grade::Good);
  EXPECT_NE(immediate.memoryState.s_short, later.memoryState.s_short);
  EXPECT_NE(immediate.interval, later.interval);
  EXPECT_DOUBLE_EQ(state.s_long, DEFAULT_PARAMETERS.at(2));
  const auto negative = fsrs.calculateOutcome(state, -1.0, Grade::Good);
  EXPECT_DOUBLE_EQ(negative.interval, immediate.interval);
  EXPECT_DOUBLE_EQ(negative.memoryState.d, immediate.memoryState.d);
}

TEST(Fsrs7, IntervalSolvesFixedStateCurveAcrossRetentionAndStateRanges) {
  for (const double retention : {0.0001, 0.5, 0.8, 0.9, 0.95, 0.99}) {
    const Fsrs7 fsrs{DEFAULT_PARAMETERS, retention};
    for (const double slow : {S_MIN, 0.1, 10.0, S_MAX}) {
      for (const double fast : {S_MIN, 0.5, 50.0, S_MAX}) {
        for (const double difficulty : {D_MIN, 5.0, D_MAX}) {
          const MemoryState state{slow, fast, difficulty};
          const double interval{fsrs.calculateInterval(state)};
          ASSERT_TRUE(std::isfinite(interval));
          ASSERT_GE(interval, 0.0);
          ASSERT_LE(interval, S_MAX);
          const double recall{fsrs.calculateRetrievability(state, interval)};
          // fsrs-rs accepts Newton results within 1e-3 retention error.
          // Allow a small margin for rounding in the returned interval.
          if (interval < S_MAX) EXPECT_NEAR(recall, retention, 1e-3 + 1e-7);
          else EXPECT_GE(recall + 1e-6, retention);
        }
      }
    }
  }
}

TEST(Fsrs7, HigherDesiredRetentionProducesShorterIntervals) {
  const MemoryState state{10, 2, 5};
  const double shorter{Fsrs7{DEFAULT_PARAMETERS, 0.95}.calculateInterval(state)};
  const double longer{Fsrs7{DEFAULT_PARAMETERS, 0.8}.calculateInterval(state)};
  EXPECT_LT(shorter, longer);
  EXPECT_DOUBLE_EQ((Fsrs7{DEFAULT_PARAMETERS, DR_MAX}.calculateInterval(state)), 0.0);
  EXPECT_DOUBLE_EQ((Fsrs7{DEFAULT_PARAMETERS, 0.99999}.calculateInterval(state)), 0.0);
  EXPECT_DOUBLE_EQ((Fsrs7{DEFAULT_PARAMETERS, 0.00001}.calculateInterval(state)),
                  (Fsrs7{DEFAULT_PARAMETERS, DR_MIN}.calculateInterval(state)));
}

TEST(Fsrs7, BoundsStateAcrossRepeatedReviewsAndExtremeFiniteInputs) {
  const Fsrs7 fsrs;
  MemoryState state{fsrs.initialState(Grade::Good)};
  for (int i{0}; i < 100; ++i) {
    state = fsrs.nextState(state, i % 2 ? 0.0001 : 36500.0, static_cast<Grade>(i % 4 + 1));
    EXPECT_GE(state.s_long, S_MIN);
    EXPECT_LE(state.s_long, S_MAX);
    EXPECT_GE(state.s_short, S_MIN);
    EXPECT_LE(state.s_short, S_MAX);
    EXPECT_GE(state.d, D_MIN);
    EXPECT_LE(state.d, D_MAX);
    EXPECT_TRUE(std::isfinite(fsrs.calculateInterval(state)));
  }
  EXPECT_DOUBLE_EQ(fsrs.calculateInterval({-1, -1, -1}), fsrs.calculateInterval({S_MIN, S_MIN, D_MIN}));
  EXPECT_DOUBLE_EQ(fsrs.calculateInterval({1e30, 1e30, 1e30}),
                  fsrs.calculateInterval({S_MAX, S_MAX, D_MAX}));
}

TEST(Fsrs7, ExtremeValidCurveParametersRemainFiniteAndSolveTinyIntervals) {
  auto parameters = DEFAULT_PARAMETERS;
  parameters.at(23) = 0.01;
  parameters.at(25) = 0.2;
  parameters.at(33) = 0.6;
  const Fsrs7 fsrs{parameters, 0.99};
  const MemoryState state{S_MIN, S_MIN, D_MIN};
  const auto interval = fsrs.calculateInterval(state);
  ASSERT_GT(interval, 0.0);
  EXPECT_LT(interval, MIN_T);
  EXPECT_NEAR(fsrs.calculateRetrievability(state, interval), 0.99, 1e-6);
  double previous{1.0};
  for (const double time : {0.0, 1e-30, 1e-20, 1e-10, 1.0, S_MAX}) {
    const auto recall = fsrs.calculateRetrievability(state, time);
    ASSERT_TRUE(std::isfinite(recall));
    EXPECT_GE(recall, 0.0);
    EXPECT_LE(recall, previous);
    previous = recall;
  }
}

TEST(Fsrs7, RejectsInvalidParametersRetentionGradesAndNonfiniteInputs) {
  const double nan{std::numeric_limits<double>::quiet_NaN()};
  const double inf{std::numeric_limits<double>::infinity()};
  for (const double retention : {0.0, 1.0, -0.1, nan, inf}) {
    EXPECT_THROW((Fsrs7{DEFAULT_PARAMETERS, retention}), FsrsValidationError);
  }
  for (std::size_t i{0}; i < DEFAULT_PARAMETERS.size(); ++i) {
    for (const double value : {nan, inf, -1.0, 1e10}) {
      auto parameters = DEFAULT_PARAMETERS;
      parameters.at(i) = value;
      EXPECT_THROW((Fsrs7{parameters}), FsrsValidationError);
    }
  }
  auto unordered = DEFAULT_PARAMETERS;
  unordered.at(1) = unordered.at(0) / 2;
  EXPECT_THROW((Fsrs7{unordered}), FsrsValidationError);
  unordered = DEFAULT_PARAMETERS;
  unordered.at(25) = 0.8;
  unordered.at(26) = 0.7;
  EXPECT_THROW((Fsrs7{unordered}), FsrsValidationError);
  const Fsrs7 fsrs;
  for (const auto grade : {static_cast<Grade>(0), static_cast<Grade>(5)}) {
    EXPECT_THROW(fsrs.initialState(grade), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateOutcome(MemoryState{10, 2, 5}, 1.0, grade), FsrsValidationError);
  }
  for (const double value : {nan, inf, -inf}) {
    EXPECT_THROW(fsrs.calculateInterval({value, 2, 5}), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateInterval({10, value, 5}), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateInterval({10, 2, value}), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateRetrievability({10, 2, 5}, value), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateOutcome(std::nullopt, value, Grade::Good), FsrsValidationError);
  }
}

}
