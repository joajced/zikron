#pragma once

#include <zikron/scheduling/Fsrs7.hpp>

namespace zikron::scheduling {

struct PreviousReview {
  MemoryState memoryState;
  TimestampSecs lastReviewDate;
};

struct ScheduledReview {
  Grade grade;
  MemoryState memoryState;
  TimestampSecs reviewDate;
  std::chrono::seconds interval;
  TimestampSecs dueDate;
};

class Scheduler {
public:
  explicit Scheduler(Fsrs7 fsrs = Fsrs7{});

  /**
   * @brief Calculates an interval and outcome for each possible answer.
   *
   * nullopt represents a first review.
   */
  std::array<ScheduledReview, 4> calculateIntervals(std::optional<PreviousReview> previous,
                                       TimestampSecs reviewDate) const;
  ScheduledReview schedule(std::optional<PreviousReview> previous,
                           TimestampSecs reviewDate, Grade grade) const;

private:
  Fsrs7 fsrs_;
};

}
