#pragma once

import std;

namespace zikron::decks {

inline constexpr std::int32_t DEFAULT_NEW_CARDS_PER_DAY{20};
inline constexpr std::int32_t DEFAULT_MAXIMUM_REVIEWS_PER_DAY{200};

struct DeckOptionsGroup {
  std::int64_t id;
  std::string name;
  std::int32_t newCardsPerDay;
  std::int32_t maximumReviewsPerDay;
};

}
