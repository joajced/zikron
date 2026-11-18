#include <zikron/cards/CardService.hpp>

namespace zikron::cards {

CardService::CardService(storage::CardRepository& repository, storage::CardTypeRepository& cardTypes) noexcept
  : repository_{repository}
  , cardTypes_{cardTypes}
{}

Card CardService::createCard(std::int64_t deckId, std::int64_t cardTypeId) {
  if (deckId <= 0 || cardTypeId <= 0) {
    throw std::invalid_argument{"Deck ID and card type ID must be positive"};
  }
  if (!cardTypes_.findCardTypeById(cardTypeId)) {
    throw std::out_of_range{"Card type does not exist"};
  }
  Card card{deckId, cardTypeId};
  if (!repository_.saveCard(card)) {
    if (repository_.getLastSaveError() == storage::CardRepository::SaveError::MissingDeck) {
      throw std::out_of_range{"Deck does not exist"};
    }
    if (repository_.getLastSaveError() == storage::CardRepository::SaveError::MissingCardType) {
      throw std::out_of_range{"Card type does not exist"};
    }
    throw std::runtime_error{repository_.getLastError()};
  }
  return card;
};

}
