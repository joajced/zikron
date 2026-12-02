#include <zikron/cards/CardService.hpp>

namespace zikron::cards {

CardService::CardService(persistence::CardRepository& repository, persistence::CardTypeRepository& cardTypes) noexcept
  : repository_{repository}
  , cardTypes_{cardTypes}
{}

void CardService::validateFields(std::int64_t cardTypeId,
                                 const std::map<Uuid, std::string>& fields) {
  const auto type = cardTypes_.findCardTypeById(cardTypeId);
  if (!type) throw std::out_of_range{"Card type does not exist"};
  for (const auto& [fieldId, value] : fields) {
    if (std::ranges::none_of(type->getFieldDefinitions(), [&](const auto& field) { return field.id == fieldId; })) {
      throw std::invalid_argument{"Field does not belong to the card type"};
    }
  }
}

void CardService::saveCard(Card& card) {
  checkSaveResult(repository_.saveCard(card));
}

void CardService::saveCard(Card& card, const persistence::SqliteTransaction& transaction) {
  checkSaveResult(repository_.saveCard(card, transaction));
}

void CardService::checkSaveResult(bool saved) const {
  if (!saved) {
    switch (repository_.getLastSaveError()) {
      case persistence::CardRepository::SaveError::MissingDeck:
        throw std::out_of_range{"Deck does not exist"};
      case persistence::CardRepository::SaveError::MissingCardType:
        throw std::out_of_range{"Card type does not exist"};
      case persistence::CardRepository::SaveError::InvalidField:
        throw std::invalid_argument{"Field does not belong to the card type"};
      default:
        throw std::runtime_error{repository_.getLastError()};
    }
  }
}

Card CardService::createCard(std::int64_t deckId, std::int64_t cardTypeId,
                             std::map<Uuid, std::string> fields, std::set<std::string> tags) {
  if (deckId <= 0 || cardTypeId <= 0) {
    throw std::invalid_argument{"Deck ID and card type ID must be positive"};
  }
  validateFields(cardTypeId, fields);
  Card card{deckId, cardTypeId};
  card.setFields(std::move(fields));
  card.setTags(std::move(tags));
  saveCard(card);
  return card;
}

Card CardService::getCardById(const Uuid& cardId) {
  auto card = repository_.findCardById(cardId);
  if (!card) throw std::out_of_range{"Card does not exist"};
  return std::move(*card);
}

std::optional<Card> CardService::getNextIntradayCard(std::int64_t deckId, TimestampSecs dayStart,
                                                       TimestampSecs dueThrough, bool allowReviews) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findNextIntradayCard(deckId, dayStart, dueThrough, allowReviews);
}

std::optional<Card> CardService::getNextScheduledCard(std::int64_t deckId, TimestampSecs dayStart,
                                                        TimestampSecs dayEnd, bool allowReviews) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findNextScheduledCard(deckId, dayStart, dayEnd, allowReviews);
}

std::optional<Card> CardService::getNextNewCard(std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findNextNewCard(deckId);
}

std::vector<Card> CardService::getCardsByDeckId(std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findCardsByDeckId(deckId);
}

std::vector<Card> CardService::getCardsByCardTypeId(std::int64_t cardTypeId) {
  if (cardTypeId <= 0) throw std::invalid_argument{"Card type ID must be positive"};
  return repository_.findCardsByCardTypeId(cardTypeId);
}

Card CardService::updateCardContent(const Uuid& cardId, std::map<Uuid, std::string> fields,
                                    std::set<std::string> tags) {
  auto card = getCardById(cardId);
  validateFields(card.getCardTypeId(), fields);
  card.setFields(std::move(fields));
  card.setTags(std::move(tags));
  card.setDateModified(std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
  saveCard(card);
  return card;
}

std::map<std::int64_t, review::ReviewCounts> CardService::getReviewCounts(TimestampSecs dueBefore, std::optional<std::int64_t> deckId) {
  return repository_.countCardsForReview(dueBefore, deckId);
}

CardPage CardService::browseCards(const BrowseQuery& query) {
  return repository_.browseCards(query);
}

void CardService::deleteCard(const Uuid& id) {
  if (!repository_.deleteCard(id)) throw std::out_of_range{"Card does not exist"};
}

std::vector<Uuid> CardService::getMatchingCardIds(const BrowseQuery& query, const std::set<Uuid>& excludedIds) {
  return repository_.findMatchingCardIds(query, excludedIds);
}

std::int64_t CardService::deleteCards(const std::vector<Uuid>& ids) {
  if (ids.empty()) throw std::invalid_argument{"Select at least one card."};
  return repository_.deleteCards(ids);
}

std::int64_t CardService::addTagsToCards(const std::vector<Uuid>& ids, const std::set<std::string>& tags) {
  if (ids.empty()) throw std::invalid_argument{"Select at least one card."};
  if (tags.empty() || tags.contains("")) throw std::invalid_argument{"Enter at least one nonempty tag."};
  return repository_.addTagsToCards(ids, tags);
}

std::vector<std::string> CardService::getTags() {
  return repository_.findTags();
}

}
