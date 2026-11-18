#pragma once

#include <zikron/storage/CardRepository.hpp>
#include <zikron/storage/CardTypeRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  CardService(storage::CardRepository& repository, storage::CardTypeRepository& cardTypes) noexcept;

  /**
   * @brief Create a card in the specified deck with an existing card type.
   */
  Card createCard(std::int64_t deckId, std::int64_t cardTypeId);

private:
  zikron::storage::CardRepository& repository_;
  zikron::storage::CardTypeRepository& cardTypes_;
};

}
