#pragma once

#include <zikron/storage/CardRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  explicit CardService(storage::CardRepository& repository) noexcept;

  /**
   * @brief Create a card in the specified deck.
   */
  Card createCard(std::int64_t deckId);

private:
  zikron::storage::CardRepository& repository_;
};

}
