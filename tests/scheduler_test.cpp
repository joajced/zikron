#include <gtest/gtest.h>
#include <zikron/scheduling/Scheduler.hpp>

namespace {

using namespace zikron::scheduling;
using namespace std::chrono;

TEST(Scheduler, FirstReviewCalculatesIntervalsForAllGradesWithoutPreviousState) {
  const Scheduler scheduler;
  const Fsrs7 fsrs;
  const TimestampSecs now{seconds{1700000000}};
  const auto options = scheduler.calculateIntervals(std::nullopt, now);
  for (std::size_t i{0}; i < options.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto expected = fsrs.calculateOutcome(std::nullopt, 0.0, grade);
    const auto& option = options.at(i);
    EXPECT_EQ(option.grade, grade);
    EXPECT_DOUBLE_EQ(option.memoryState.s_long, expected.memoryState.s_long);
    EXPECT_DOUBLE_EQ(option.memoryState.s_short, expected.memoryState.s_short);
    EXPECT_DOUBLE_EQ(option.memoryState.d, expected.memoryState.d);
    EXPECT_EQ(option.reviewDate, now);
    EXPECT_EQ(option.dueDate, now + option.interval);
    EXPECT_GE(option.interval.count(), 1);
    const double rawSeconds{expected.interval * 86400.0};
    EXPECT_GE(option.interval.count(), rawSeconds);
    EXPECT_LT(option.interval.count(), rawSeconds + 1.0);
  }
}

TEST(Scheduler, CalculateIntervalsUsesSameOriginalStateAndFractionalElapsedDaysForEveryGrade) {
  const Fsrs7 fsrs;
  const Scheduler scheduler{fsrs};
  const PreviousReview previous{{10.0, 2.0, 5.0}, TimestampSecs{seconds{1700000000}}};
  const auto now = previous.lastReviewDate + hours{6};
  const auto options = scheduler.calculateIntervals(previous, now);
  for (std::size_t i{0}; i < options.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto expected = fsrs.calculateOutcome(previous.memoryState, 0.25, grade);
    const auto selected = scheduler.schedule(previous, now, grade);
    const auto& option = options.at(i);
    EXPECT_DOUBLE_EQ(option.memoryState.s_long, expected.memoryState.s_long);
    EXPECT_DOUBLE_EQ(option.memoryState.s_short, expected.memoryState.s_short);
    EXPECT_DOUBLE_EQ(option.memoryState.d, expected.memoryState.d);
    EXPECT_EQ(selected.dueDate, option.dueDate);
    EXPECT_EQ(selected.interval, option.interval);
    EXPECT_DOUBLE_EQ(selected.memoryState.s_long, option.memoryState.s_long);
    EXPECT_DOUBLE_EQ(selected.memoryState.s_short, option.memoryState.s_short);
    EXPECT_DOUBLE_EQ(selected.memoryState.d, option.memoryState.d);
  }
  EXPECT_DOUBLE_EQ(previous.memoryState.s_long, 10.0);
  EXPECT_DOUBLE_EQ(previous.memoryState.s_short, 2.0);
  EXPECT_DOUBLE_EQ(previous.memoryState.d, 5.0);
}

TEST(Scheduler, SelectedOutcomeCanBeUsedForTheNextReview) {
  const Scheduler scheduler;
  const Fsrs7 fsrs;
  const TimestampSecs now{seconds{1700000000}};
  const auto first = scheduler.schedule(std::nullopt, now, Grade::Good);
  const auto nextTime = now + hours{24};
  const auto second = scheduler.schedule(
    PreviousReview{first.memoryState, first.reviewDate}, nextTime, Grade::Again);
  const auto expected = fsrs.calculateOutcome(first.memoryState, 1.0, Grade::Again);
  EXPECT_DOUBLE_EQ(second.memoryState.s_long, expected.memoryState.s_long);
  EXPECT_DOUBLE_EQ(second.memoryState.s_short, expected.memoryState.s_short);
  EXPECT_DOUBLE_EQ(second.memoryState.d, expected.memoryState.d);
  EXPECT_EQ(second.reviewDate, nextTime);
  EXPECT_EQ(second.dueDate, nextTime + second.interval);
}

TEST(Scheduler, UsesConfiguredFsrsAndEnforcesOneSecondMinimum) {
  const TimestampSecs now{seconds{1700000000}};
  const Scheduler scheduler{Fsrs7{DEFAULT_PARAMETERS, DR_MAX}};
  const auto outcome = scheduler.schedule(std::nullopt, now, Grade::Good);
  EXPECT_EQ(outcome.interval, seconds{1});
  EXPECT_EQ(outcome.dueDate, now + seconds{1});

  auto parameters = DEFAULT_PARAMETERS;
  parameters.at(0) = 0.2;
  const Fsrs7 fsrs{parameters, 0.95};
  const auto configured = Scheduler{fsrs}.schedule(std::nullopt, now, Grade::Again);
  EXPECT_DOUBLE_EQ(configured.memoryState.s_long, 0.2);
  const auto expected = fsrs.calculateOutcome(std::nullopt, 0.0, Grade::Again);
  EXPECT_EQ(configured.interval,
    std::max(seconds{1}, ceil<seconds>(duration<double, std::ratio<86400>>{expected.interval})));
}

TEST(Scheduler, AllowsImmediateReviewButRejectsReversedTimeAndInvalidGrades) {
  const Scheduler scheduler;
  const PreviousReview previous{{10.0, 2.0, 5.0}, TimestampSecs{seconds{1700000000}}};
  EXPECT_NO_THROW(scheduler.calculateIntervals(previous, previous.lastReviewDate));
  EXPECT_THROW(scheduler.calculateIntervals(previous, previous.lastReviewDate - seconds{1}), std::invalid_argument);
  EXPECT_THROW(scheduler.schedule(previous, previous.lastReviewDate, static_cast<Grade>(0)),
               FsrsValidationError);
  EXPECT_THROW(scheduler.schedule(std::nullopt, previous.lastReviewDate, static_cast<Grade>(5)),
               FsrsValidationError);
}

TEST(Scheduler, HandlesTimestampLimitsWithoutOverflow) {
  const Scheduler scheduler;
  EXPECT_THROW(scheduler.schedule(std::nullopt, TimestampSecs::max(), Grade::Good),
               std::overflow_error);
  const PreviousReview previous{{10.0, 2.0, 5.0}, TimestampSecs::min()};
  EXPECT_NO_THROW(scheduler.schedule(previous, TimestampSecs{seconds{0}}, Grade::Good));
  EXPECT_NO_THROW(scheduler.schedule(std::nullopt, TimestampSecs::min(), Grade::Good));
}

}
