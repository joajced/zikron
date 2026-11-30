#pragma once

import std;

namespace zikron::review {

enum class ReviewPhase : std::int32_t {
  New        = 0,
  Learning   = 1,
  Review     = 2,
  Relearning = 3
};

}
