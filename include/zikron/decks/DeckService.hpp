#pragma once

#include <zikron/storage/DeckRepository.hpp>

namespace zikron::decks {

class DeckService {
public:
  explicit DeckService(const std::filesystem::path& databasePath = "data/zikron.sqlite3");

  /**
   * @brief Create a named deck and return it with its database-assigned ID.
   */
  Deck createDeck(std::string name);

private:
  zikron::storage::DeckRepository repository_;
};

}
