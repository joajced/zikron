#pragma once

#include <zikron/storage/DeckRepository.hpp>

namespace zikron::decks {

class DeckService {
public:
  explicit DeckService(storage::DeckRepository& repository) noexcept;

  /**
   * @brief Create a named deck and return it with its database-assigned ID.
   */
  Deck createDeck(std::string name);

  Deck getDeckById(std::int64_t deckId);

private:
  zikron::storage::DeckRepository& deckRepository_;
};

}
