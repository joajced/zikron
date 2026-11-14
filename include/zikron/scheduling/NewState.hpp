#pragma once

#include <zikron/revlog/RevlogReviewKind.hpp>
#include <zikron/scheduling/IntervalKind.hpp>

import std;

namespace zikron::scheduling {

struct NewState {
  std::uint32_t position_{0};

  IntervalKind getIntervalKind() const noexcept {
    return IntervalKind::inSecs(0);
  }

  revlog::RevlogReviewKind getRevlogKind() const noexcept {
    return revlog::RevlogReviewKind::LEARNING;
  }
};

}
