#pragma once

#include <zikron/scheduling/FsrsMemoryState.hpp>

import std;

namespace zikron::scheduling {

struct LearnState {
  std::uint32_t remainingSteps_{0};
  std::uint32_t scheduledSecs_{0};
  std::uint32_t elapsedSecs_{0};
  std::optional<FsrsMemoryState> memoryState_;

  // TODO: Enable when the interval, review-log and scheduling types exist.
  /*
  IntervalKind getIntervalKind() const {
    return IntervalKind::inSecs(scheduledSecs_);
  }

  RevlogReviewKind getRevlogKind() const {
    return RevlogReviewKind::LEARNING;
  }

  SchedulingStates nextStates(const StateContext& context) const;
  */
};

}
