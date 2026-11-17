#include <zikron/decks/DeckService.hpp>

namespace zikron::decks {

DeckService::DeckService(storage::DeckRepository& repository) noexcept
  : deckRepository_{repository}
{}

Deck DeckService::createDeck(std::string name) {
  if (name.find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
    throw std::invalid_argument{"Deck name must not be blank"};
  }
  Deck deck{std::move(name)};
  if (!deckRepository_.saveDeck(deck)) {
    throw std::runtime_error{deckRepository_.getLastError()};
  }
  return deck;
}

Deck DeckService::getDeckById(std::int64_t deckId) {
  std::optional<zikron::decks::Deck> foundDeck{deckRepository_.findDeckById(deckId)};
  if (!foundDeck) {
    throw std::out_of_range(std::format("Deck with ID {} was not found in the database", deckId));
  }
  return *foundDeck;
}

}
