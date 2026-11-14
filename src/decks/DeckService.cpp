#include <zikron/decks/DeckService.hpp>

namespace zikron::decks {

DeckService::DeckService(const std::filesystem::path& databasePath)
  : repository_{databasePath}
{}

Deck DeckService::createDeck(std::string name) {
  if (name.find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
    throw std::invalid_argument{"Deck name must not be blank"};
  }
  Deck deck{std::move(name)};
  if (!repository_.saveDeck(deck)) {
    throw std::runtime_error{repository_.getLastError()};
  }
  return deck;
}

}
