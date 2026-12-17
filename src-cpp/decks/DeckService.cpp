#include <zikron/decks/DeckService.hpp>

namespace zikron::decks {

DeckService::DeckService(persistence::DeckRepository& repository) noexcept
  : deckRepository_{repository}
{}

Deck DeckService::createDeck(std::string name, std::string icon) {
  if (name.find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
    throw std::invalid_argument{"Deck name must not be blank"};
  }
  Deck deck{std::move(name), std::move(icon)};
  if (!deckRepository_.saveDeck(deck)) {
    throw std::runtime_error{deckRepository_.getLastError()};
  }
  return deck;
}

Deck DeckService::editDeck(std::int64_t deckId, std::optional<std::string> name,
                           std::optional<std::string> icon) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  if (!name && !icon) throw std::invalid_argument{"Provide a deck name or icon"};
  if (name && name->find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
    throw std::invalid_argument{"Deck name must not be blank"};
  }
  auto deck = getDeckById(deckId);
  if (name) deck.setName(std::move(*name));
  if (icon) deck.setIcon(std::move(*icon));
  if (!deckRepository_.saveDeck(deck)) throw std::runtime_error{deckRepository_.getLastError()};
  return deck;
}

std::vector<Deck> DeckService::getAllDecks(bool includeEmptyDefault) {
  return deckRepository_.findAllDecks(includeEmptyDefault);
}

Deck DeckService::getDeckById(std::int64_t deckId) {
  std::optional<zikron::decks::Deck> foundDeck{deckRepository_.findDeckById(deckId)};
  if (!foundDeck) {
    throw std::out_of_range(std::format("Deck with ID {} was not found in the database", deckId));
  }
  return *foundDeck;
}

DeckOptionsGroup DeckService::getDeckOptions(std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  auto options = deckRepository_.findDeckOptions(deckId);
  if (!options) throw std::out_of_range{"Deck does not exist"};
  return std::move(*options);
}

std::map<std::int64_t, DeckOptionsGroup> DeckService::getAllDeckOptions() {
  return deckRepository_.findAllDeckOptions();
}

DeckOptionsGroup DeckService::editDeckOptions(std::int64_t deckId, std::optional<std::int32_t> newCardsPerDay,
                                             std::optional<std::int32_t> maximumReviewsPerDay) {
  if ((!newCardsPerDay && !maximumReviewsPerDay) || (newCardsPerDay && *newCardsPerDay < 0)
      || (maximumReviewsPerDay && *maximumReviewsPerDay < 0)) {
    throw std::invalid_argument{"Provide nonnegative integer daily limits"};
  }
  auto options = getDeckOptions(deckId);
  if (newCardsPerDay) options.newCardsPerDay = *newCardsPerDay;
  if (maximumReviewsPerDay) options.maximumReviewsPerDay = *maximumReviewsPerDay;
  if (!deckRepository_.saveDeckOptions(options)) throw std::out_of_range{"Deck options group does not exist"};
  return options;
}

void DeckService::deleteDeck(std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  if (!deckRepository_.deleteDeck(deckId)) throw std::out_of_range{"Deck does not exist"};
}

}
