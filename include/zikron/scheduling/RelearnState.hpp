#pragma once

#include <zikron/revlog/RevlogReviewKind.hpp>
#include <zikron/scheduling/IntervalKind.hpp>
#include <zikron/scheduling/LearnState.hpp>
#include <zikron/scheduling/ReviewState.hpp>

namespace zikron::scheduling {

struct RelearnState {
  LearnState learning_;
  ReviewState review_;

  IntervalKind getIntervalKind() const noexcept {
    return learning_.getIntervalKind();
  }

  revlog::RevlogReviewKind getRevlogKind() const noexcept {
    return revlog::RevlogReviewKind::RELEARNING;
  }

  // TODO: Enable when StateContext and SchedulingStates exist.
  /*
  SchedulingStates nextStates(const StateContext& context) const;
  */
};

}
