#pragma once

#include <zikron/scheduling/FsrsMemoryState.hpp>

import std;

namespace zikron::scheduling {

struct ReviewState {
  std::uint32_t scheduledDays_{0};
  std::uint32_t elapsedDays_{0};
  float easeFactor_{2.5f};
  std::uint32_t lapses_{0};
  bool leeched_{false};
  std::optional<FsrsMemoryState> memoryState_;

  std::int64_t getDaysLate() const noexcept {
    return static_cast<std::int64_t>(elapsedDays_) - scheduledDays_;
  }

  // TODO: Enable when the interval, review-log and scheduling types exist.
  /*
  IntervalKind getIntervalKind() const {
    return IntervalKind::inDays(scheduledDays_);
  }

  RevlogReviewKind getRevlogKind() const {
    // Anki also labels early reviews as Filtered in the review log.
    return getDaysLate() < 0
      ? RevlogReviewKind::FILTERED
      : RevlogReviewKind::REVIEW;
  }

  SchedulingStates nextStates(const StateContext& context) const;
  */
};

}
