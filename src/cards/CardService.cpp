#include <zikron/cards/CardService.hpp>

namespace zikron::cards {

CardService::CardService(const std::filesystem::path& databasePath)
  : repository_{databasePath}
{}

Card CardService::createCard(std::int64_t deckId) {
  Card card{deckId};
  if (!repository_.saveCard(card)) {
    if (repository_.getLastSaveError() == storage::CardRepository::SaveError::MissingDeck) {
      throw std::out_of_range{"Deck does not exist"};
    }
    throw std::runtime_error{repository_.getLastError()};
  }
  return card;
};

}
