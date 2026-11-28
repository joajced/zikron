#include <zikron/decks/DeckService.hpp>

namespace zikron::decks {

DeckService::DeckService(persistence::DeckRepository& repository) noexcept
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

Deck DeckService::renameDeck(std::int64_t deckId, std::string name) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  if (name.find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
    throw std::invalid_argument{"Deck name must not be blank"};
  }
  auto deck = getDeckById(deckId);
  deck.setName(std::move(name));
  if (!deckRepository_.saveDeck(deck)) throw std::runtime_error{deckRepository_.getLastError()};
  return deck;
}

std::vector<Deck> DeckService::getAllDecks() {
  return deckRepository_.findAllDecks();
}

Deck DeckService::getDeckById(std::int64_t deckId) {
  std::optional<zikron::decks::Deck> foundDeck{deckRepository_.findDeckById(deckId)};
  if (!foundDeck) {
    throw std::out_of_range(std::format("Deck with ID {} was not found in the database", deckId));
  }
  return *foundDeck;
}

void DeckService::deleteDeck(std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  if (!deckRepository_.deleteDeck(deckId)) throw std::out_of_range{"Deck does not exist"};
}

}
