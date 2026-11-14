#pragma once

import std;

namespace zikron::revlog {

// Numeric values match Anki's review-history categories.
enum class RevlogReviewKind : std::uint8_t {
  LEARNING = 0,
  REVIEW = 1,
  RELEARNING = 2,
  FILTERED = 3, // Early review or preview without rescheduling.
  MANUAL = 4, // Manually changed due date or reset.
  RESCHEDULED = 5 // Recalculated schedule, e.g. after changing settings.
};

}
