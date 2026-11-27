#pragma once

#include <zikron/persistence/DeckRepository.hpp>

namespace zikron::decks {

class DeckService {
public:
  explicit DeckService(persistence::DeckRepository& repository) noexcept;

  /**
   * @brief Create a named deck and return it with its database-assigned ID.
   */
  Deck createDeck(std::string name);

  std::vector<Deck> getAllDecks();
  Deck getDeckById(std::int64_t deckId);
  Deck renameDeck(std::int64_t deckId, std::string name);
  void deleteDeck(std::int64_t deckId);

private:
  zikron::persistence::DeckRepository& deckRepository_;
};

}
