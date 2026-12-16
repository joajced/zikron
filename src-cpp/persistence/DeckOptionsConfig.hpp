#pragma once

#include <zikron/decks/DeckOptionsGroup.hpp>

namespace zikron::persistence {

inline std::string deckOptionsConfig(
    std::int32_t newCardsPerDay = decks::DEFAULT_NEW_CARDS_PER_DAY,
    std::int32_t maximumReviewsPerDay = decks::DEFAULT_MAXIMUM_REVIEWS_PER_DAY) {
  return std::format(R"({{"newCardsPerDay":{},"maximumReviewsPerDay":{}}})",
                     newCardsPerDay, maximumReviewsPerDay);
}

}
