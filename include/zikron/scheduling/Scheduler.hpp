#pragma once

#include <zikron/scheduling/SchedulingState.hpp>

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::scheduling {

enum class CardRating : std::uint8_t {
  AGAIN = 0,
  HARD = 1,
  GOOD = 2,
  EASY = 3
};

/**
 * @brief Calculates the next FSRS state.
 */
class Scheduler {
public:
  SchedulingState review(const SchedulingState& current, CardRating rating, TimestampSecs now) const;
};

}
