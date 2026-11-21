#include <zikron/scheduling/Scheduler.hpp>

namespace zikron::scheduling {

Scheduler::Scheduler(Fsrs7 fsrs)
  : fsrs_{std::move(fsrs)}
{}

std::array<ScheduledReview, 4> Scheduler::calculateIntervals(
    const std::optional<PreviousReview> previous, const TimestampSecs reviewDate) const {
  return {
    schedule(previous, reviewDate, Grade::Again),
    schedule(previous, reviewDate, Grade::Hard),
    schedule(previous, reviewDate, Grade::Good),
    schedule(previous, reviewDate, Grade::Easy)
  };
}

ScheduledReview Scheduler::schedule(const std::optional<PreviousReview> previous,
                                    const TimestampSecs reviewDate, const Grade grade) const {
  std::optional<MemoryState> memoryState;
  double elapsedDays{0.0};
  if (previous) {
    if (previous->lastReviewDate > reviewDate) {
      throw std::invalid_argument{"Review time cannot precede the previous review"};
    }
    memoryState = previous->memoryState;
    // Subtract after widening to avoid overflow across the timestamp range.
    const double elapsedSeconds{
      static_cast<double>(reviewDate.time_since_epoch().count())
      - static_cast<double>(previous->lastReviewDate.time_since_epoch().count())};
    elapsedDays = elapsedSeconds / 86400.0;
  }

  const auto result = fsrs_.calculateOutcome(memoryState, elapsedDays, grade);
  // Keep fractional-day intervals. Round up to whole seconds, with a one-second minimum.
  const auto interval = std::max(std::chrono::seconds{1},
    std::chrono::ceil<std::chrono::seconds>(
      std::chrono::duration<double, std::ratio<86400>>{result.interval}));
  if (reviewDate > TimestampSecs::max() - interval) {
    throw std::overflow_error{"Scheduled due date exceeds the timestamp range"};
  }
  return {
    .grade = grade,
    .memoryState = result.memoryState,
    .reviewDate = reviewDate,
    .interval = interval,
    .dueDate = reviewDate + interval
  };
}

}
