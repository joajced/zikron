#pragma once

#include <zikron/revlog/RevlogReviewKind.hpp>
#include <zikron/scheduling/IntervalKind.hpp>
#include <zikron/scheduling/FsrsMemoryState.hpp>

import std;

namespace zikron::scheduling {

struct LearnState {
  std::uint32_t remainingSteps_{0};
  std::uint32_t scheduledSecs_{0};
  std::uint32_t elapsedSecs_{0};
  std::optional<FsrsMemoryState> memoryState_;

  IntervalKind getIntervalKind() const noexcept {
    return IntervalKind::inSecs(scheduledSecs_);
  }

  revlog::RevlogReviewKind getRevlogKind() const noexcept {
    return revlog::RevlogReviewKind::LEARNING;
  }

  // TODO: Enable when StateContext and SchedulingStates exist.
  /*
  SchedulingStates nextStates(const StateContext& context) const;
  */
};

}
