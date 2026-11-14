#pragma once

#include <zikron/storage/CardRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  explicit CardService(const std::filesystem::path& databasePath = "data/zikron.sqlite3");

  /**
   * @brief Create a card in the specified deck.
   */
  Card createCard(std::int64_t deckId);

private:
  zikron::storage::CardRepository repository_;
};

}
