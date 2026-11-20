#include <gtest/gtest.h>
#include <zikron/scheduling/Fsrs7.hpp>

namespace {

using namespace zikron::scheduling;

TEST(Fsrs7, FirstReviewMatchesUpstreamReferenceExamples) {
  // fsrs-rs src/inference.rs next_states doctest, 34-weight FSRS-7 defaults.
  // Float arithmetic and the choice of interval solver can differ slightly.
  const std::array<MemoryState, 4> expected{{
    {0.1104f, 0.08832f, 6.1686f}, {2.2395f, 1.7916001f, 5.261278f},
    {3.9221f, 3.13768f, 3.5307243f}, {11.7841f, 9.427279f, 1.0f}
  }};
  const std::array intervals{3.8275626e-5f, 0.5974598f, 4.7777247f, 53.869392f};
  const Fsrs7 fsrs;
  for (std::size_t i{0}; i < expected.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto result = fsrs.review(std::nullopt, 0.0f, grade);
    EXPECT_NEAR(result.memoryState.s_long, expected.at(i).s_long, 1e-6f);
    EXPECT_NEAR(result.memoryState.s_short, expected.at(i).s_short, 1e-6f);
    EXPECT_NEAR(result.memoryState.d, expected.at(i).d, 1e-6f);
    EXPECT_NEAR(result.interval, intervals.at(i), std::max(1e-8f, intervals.at(i) * 1e-4f));
    EXPECT_NEAR(fsrs.calculateRetrievability(result.memoryState, result.interval), 0.9f, 1e-6f);
  }
}

TEST(Fsrs7, CurveMatchesHighPrecisionEquationValues) {
  // Independently evaluated FSRS-7 equations using 50-digit decimal arithmetic.
  const Fsrs7 fsrs;
  const MemoryState state{10, 2, 5};
  const std::array times{0.0f, 0.01f, 0.25f, 7.0f, 30.0f};
  const std::array expected{0.99999f, 0.9769494058f, 0.9638661203f, 0.9195176343f, 0.8574372458f};
  for (std::size_t i{0}; i < times.size(); ++i) {
    EXPECT_NEAR(fsrs.calculateRetrievability(state, times.at(i)), expected.at(i), 2e-7f);
  }
}

TEST(Fsrs7, ReviewUpdatesMatchHighPrecisionEquationValues) {
  const Fsrs7 fsrs;
  const MemoryState state{10, 2, 5};
  // Each grade starts from the SAME old state, after one quarter of a day.
  const std::array<MemoryState, 4> expected{{
    {2.3252096604f, 0.1645197333f, 9.2596492334f},
    {13.1764673475f, 48.7870703351f, 6.9766850017f},
    {14.9647817248f, 77.9283841855f, 4.9523000017f},
    {14.9647817248f, 84.5265607712f, 2.9279150017f}
  }};
  for (std::size_t i{0}; i < expected.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto result = fsrs.review(state, 0.25f, grade);
    EXPECT_NEAR(result.memoryState.s_long, expected.at(i).s_long, 1e-5f);
    EXPECT_NEAR(result.memoryState.s_short, expected.at(i).s_short, 3e-5f);
    EXPECT_NEAR(result.memoryState.d, expected.at(i).d, 2e-6f);
    EXPECT_NEAR(fsrs.calculateRetrievability(result.memoryState, result.interval), 0.9f, 1e-6f);
    EXPECT_FLOAT_EQ(fsrs.calculateInterval(state, 0.25f, grade), result.interval);
  }
}

TEST(Fsrs7, FastTraceUsesItsOwnRecallAndIsCappedOnlyOnLapse) {
  const Fsrs7 fsrs;
  const MemoryState state{10, 2, 5};
  const auto success = fsrs.nextState(state, 0.25f, Grade::Good);
  EXPECT_GT(success.s_short, success.s_long); // No permanent short/long ordering.
  const auto lapse = fsrs.nextState(state, 0.25f, Grade::Again);
  EXPECT_LE(lapse.s_short, 0.8f * lapse.s_long);
  EXPECT_LE(lapse.s_short, state.s_short);
  EXPECT_LE(lapse.s_long, state.s_long);
  const auto capped = fsrs.nextState({0.1f, 100.0f, 5.0f}, 1.0f, Grade::Again);
  EXPECT_NEAR(capped.s_short, 0.8f * capped.s_long, 1e-7f);
}

TEST(Fsrs7, SupportsZeroAndFractionalDayReviewsWithoutMutatingInput) {
  const Fsrs7 fsrs;
  const auto state = fsrs.initialState(Grade::Good);
  const auto immediate = fsrs.review(state, 0.0f, Grade::Good);
  const auto later = fsrs.review(state, 0.25f, Grade::Good);
  EXPECT_NE(immediate.memoryState.s_short, later.memoryState.s_short);
  EXPECT_NE(immediate.interval, later.interval);
  EXPECT_FLOAT_EQ(state.s_long, DEFAULT_PARAMETERS.at(2));
  const auto negative = fsrs.review(state, -1.0f, Grade::Good);
  EXPECT_FLOAT_EQ(negative.interval, immediate.interval);
  EXPECT_FLOAT_EQ(negative.memoryState.d, immediate.memoryState.d);
}

TEST(Fsrs7, IntervalSolvesFixedStateCurveAcrossRetentionAndStateRanges) {
  for (const float retention : {0.0001f, 0.5f, 0.8f, 0.9f, 0.95f, 0.99f}) {
    const Fsrs7 fsrs{DEFAULT_PARAMETERS, retention};
    for (const float slow : {S_MIN, 0.1f, 10.0f, S_MAX}) {
      for (const float fast : {S_MIN, 0.5f, 50.0f, S_MAX}) {
        for (const float difficulty : {D_MIN, 5.0f, D_MAX}) {
          const MemoryState state{slow, fast, difficulty};
          const float interval{fsrs.calculateInterval(state)};
          ASSERT_TRUE(std::isfinite(interval));
          ASSERT_GE(interval, 0.0f);
          ASSERT_LE(interval, S_MAX);
          const float recall{fsrs.calculateRetrievability(state, interval)};
          // fsrs-rs accepts Newton results within 1e-3 retention error.
          // Allow a small margin for the public float result.
          if (interval < S_MAX) EXPECT_NEAR(recall, retention, 1e-3f + 1e-7f);
          else EXPECT_GE(recall + 1e-6f, retention);
        }
      }
    }
  }
}

TEST(Fsrs7, HigherDesiredRetentionProducesShorterIntervals) {
  const MemoryState state{10, 2, 5};
  const float shorter{Fsrs7{DEFAULT_PARAMETERS, 0.95f}.calculateInterval(state)};
  const float longer{Fsrs7{DEFAULT_PARAMETERS, 0.8f}.calculateInterval(state)};
  EXPECT_LT(shorter, longer);
  EXPECT_FLOAT_EQ((Fsrs7{DEFAULT_PARAMETERS, DR_MAX}.calculateInterval(state)), 0.0f);
  EXPECT_FLOAT_EQ((Fsrs7{DEFAULT_PARAMETERS, 0.99999f}.calculateInterval(state)), 0.0f);
  EXPECT_FLOAT_EQ((Fsrs7{DEFAULT_PARAMETERS, 0.00001f}.calculateInterval(state)),
                  (Fsrs7{DEFAULT_PARAMETERS, DR_MIN}.calculateInterval(state)));
}

TEST(Fsrs7, BoundsStateAcrossRepeatedReviewsAndExtremeFiniteInputs) {
  const Fsrs7 fsrs;
  MemoryState state{fsrs.initialState(Grade::Good)};
  for (int i{0}; i < 100; ++i) {
    state = fsrs.nextState(state, i % 2 ? 0.0001f : 36500.0f, static_cast<Grade>(i % 4 + 1));
    EXPECT_GE(state.s_long, S_MIN);
    EXPECT_LE(state.s_long, S_MAX);
    EXPECT_GE(state.s_short, S_MIN);
    EXPECT_LE(state.s_short, S_MAX);
    EXPECT_GE(state.d, D_MIN);
    EXPECT_LE(state.d, D_MAX);
    EXPECT_TRUE(std::isfinite(fsrs.calculateInterval(state)));
  }
  EXPECT_FLOAT_EQ(fsrs.calculateInterval({-1, -1, -1}), fsrs.calculateInterval({S_MIN, S_MIN, D_MIN}));
  EXPECT_FLOAT_EQ(fsrs.calculateInterval({1e30f, 1e30f, 1e30f}),
                  fsrs.calculateInterval({S_MAX, S_MAX, D_MAX}));
}

TEST(Fsrs7, ExtremeValidCurveParametersRemainFiniteAndSolveTinyIntervals) {
  auto parameters = DEFAULT_PARAMETERS;
  parameters.at(23) = 0.01f;
  parameters.at(25) = 0.2f;
  parameters.at(33) = 0.6f;
  const Fsrs7 fsrs{parameters, 0.99f};
  const MemoryState state{S_MIN, S_MIN, D_MIN};
  const auto interval = fsrs.calculateInterval(state);
  ASSERT_GT(interval, 0.0f);
  EXPECT_LT(interval, MIN_T);
  EXPECT_NEAR(fsrs.calculateRetrievability(state, interval), 0.99f, 1e-6f);
  float previous{1.0f};
  for (const float time : {0.0f, 1e-30f, 1e-20f, 1e-10f, 1.0f, S_MAX}) {
    const auto recall = fsrs.calculateRetrievability(state, time);
    ASSERT_TRUE(std::isfinite(recall));
    EXPECT_GE(recall, 0.0f);
    EXPECT_LE(recall, previous);
    previous = recall;
  }
}

TEST(Fsrs7, RejectsInvalidParametersRetentionGradesAndNonfiniteInputs) {
  const float nan{std::numeric_limits<float>::quiet_NaN()};
  const float inf{std::numeric_limits<float>::infinity()};
  for (const float retention : {0.0f, 1.0f, -0.1f, nan, inf}) {
    EXPECT_THROW((Fsrs7{DEFAULT_PARAMETERS, retention}), FsrsValidationError);
  }
  for (std::size_t i{0}; i < DEFAULT_PARAMETERS.size(); ++i) {
    for (const float value : {nan, inf, -1.0f, 1e10f}) {
      auto parameters = DEFAULT_PARAMETERS;
      parameters.at(i) = value;
      EXPECT_THROW((Fsrs7{parameters}), FsrsValidationError);
    }
  }
  auto unordered = DEFAULT_PARAMETERS;
  unordered.at(1) = unordered.at(0) / 2;
  EXPECT_THROW((Fsrs7{unordered}), FsrsValidationError);
  unordered = DEFAULT_PARAMETERS;
  unordered.at(25) = 0.8f;
  unordered.at(26) = 0.7f;
  EXPECT_THROW((Fsrs7{unordered}), FsrsValidationError);
  const Fsrs7 fsrs;
  for (const auto grade : {static_cast<Grade>(0), static_cast<Grade>(5)}) {
    EXPECT_THROW(fsrs.initialState(grade), FsrsValidationError);
    EXPECT_THROW(fsrs.review(MemoryState{10, 2, 5}, 1.0f, grade), FsrsValidationError);
  }
  for (const float value : {nan, inf, -inf}) {
    EXPECT_THROW(fsrs.calculateInterval({value, 2, 5}), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateInterval({10, value, 5}), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateInterval({10, 2, value}), FsrsValidationError);
    EXPECT_THROW(fsrs.calculateRetrievability({10, 2, 5}, value), FsrsValidationError);
    EXPECT_THROW(fsrs.review(std::nullopt, value, Grade::Good), FsrsValidationError);
  }
}

}
