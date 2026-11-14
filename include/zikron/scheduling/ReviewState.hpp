#pragma once

#include <zikron/revlog/RevlogReviewKind.hpp>
#include <zikron/scheduling/IntervalKind.hpp>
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

  IntervalKind getIntervalKind() const noexcept {
    return IntervalKind::inDays(scheduledDays_);
  }

  revlog::RevlogReviewKind getRevlogKind() const noexcept {
    // Anki also labels early reviews as Filtered in the review log.
    return getDaysLate() < 0
      ? revlog::RevlogReviewKind::FILTERED
      : revlog::RevlogReviewKind::REVIEW;
  }

  // TODO: Enable when StateContext and SchedulingStates exist.
  /*
  SchedulingStates nextStates(const StateContext& context) const;
  */
};

}
