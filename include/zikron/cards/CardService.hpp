#pragma once

#include <zikron/storage/CardRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  /**
   * @brief Create a card in the specified deck.
   */
  void createCard(std::int64_t deckId);

private:
  zikron::storage::CardRepository repository_;
};

}
