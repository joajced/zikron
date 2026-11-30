#pragma once

#include <zikron/persistence/DeckRepository.hpp>

namespace zikron::decks {

class DeckService {
public:
  explicit DeckService(persistence::DeckRepository& repository) noexcept;

  /**
   * @brief Create a named deck and return it with its database-assigned ID.
   */
  Deck createDeck(std::string name, std::string icon = {});

  std::vector<Deck> getAllDecks(bool includeEmptyDefault = true);
  Deck getDeckById(std::int64_t deckId);
  Deck editDeck(std::int64_t deckId, std::optional<std::string> name,
                std::optional<std::string> icon = std::nullopt);
  void deleteDeck(std::int64_t deckId);
  DeckOptionsGroup getDeckOptions(std::int64_t deckId);
  std::map<std::int64_t, DeckOptionsGroup> getAllDeckOptions();
  DeckOptionsGroup editDeckOptions(std::int64_t deckId, std::optional<std::int32_t> newCardsPerDay,
                                   std::optional<std::int32_t> maximumReviewsPerDay);

private:
  zikron::persistence::DeckRepository& deckRepository_;
};

}
