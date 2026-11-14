#pragma once

#include <zikron/scheduling/LearnState.hpp>
#include <zikron/scheduling/ReviewState.hpp>

namespace zikron::scheduling {

struct RelearnState {
  LearnState learning_;
  ReviewState review_;

  // TODO: Enable when the interval, review-log and scheduling types exist.
  /*
  IntervalKind getIntervalKind() const {
    return learning_.getIntervalKind();
  }

  RevlogReviewKind getRevlogKind() const {
    return RevlogReviewKind::RELEARNING;
  }

  SchedulingStates nextStates(const StateContext& context) const;
  */
};

}
