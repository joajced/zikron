#pragma once

import std;

namespace zikron::scheduling {

struct NewState {
  std::uint32_t position_{0};

  // TODO: Enable when IntervalKind and RevlogReviewKind exist.
  /*
  IntervalKind getIntervalKind() const {
    return IntervalKind::inSecs(0);
  }

  RevlogReviewKind getRevlogKind() const {
    return RevlogReviewKind::LEARNING;
  }
  */
};

}
