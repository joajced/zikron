#include <zikron/cards/CardService.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::cards {

namespace {

void validateFieldsFor(const Template& type, const std::map<Uuid, std::string>& fields) {
  for (const auto& [fieldId, value] : fields) {
    if (std::ranges::none_of(type.getFieldDefinitions(), [&](const auto& field) { return field.id == fieldId; })) {
      throw std::invalid_argument{"Field does not belong to the template"};
    }
  }
}

}

CardService::CardService(persistence::CardRepository& repository, persistence::TemplateRepository& templates) noexcept
  : repository_{repository}
  , templates_{templates}
{}

void CardService::validateFields(std::int64_t templateId,
                                 const std::map<Uuid, std::string>& fields) {
  const auto type = templates_.findTemplateById(templateId);
  if (!type) throw std::out_of_range{"Template does not exist"};
  validateFieldsFor(*type, fields);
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
      case persistence::CardRepository::SaveError::MissingTemplate:
        throw std::out_of_range{"Template does not exist"};
      case persistence::CardRepository::SaveError::InvalidField:
        throw std::invalid_argument{"Field does not belong to the template"};
      default:
        throw std::runtime_error{repository_.getLastError()};
    }
  }
}

Card CardService::createCard(std::int64_t deckId, std::int64_t templateId,
                             std::map<Uuid, std::string> fields, std::set<std::string> tags) {
  if (deckId <= 0 || templateId <= 0) {
    throw std::invalid_argument{"Deck ID and template ID must be positive"};
  }
  validateFields(templateId, fields);
  Card card{deckId, templateId};
  card.setFields(std::move(fields));
  card.setTags(std::move(tags));
  saveCard(card);
  return card;
}

std::vector<std::size_t> CardService::previewImport(const CardImport& batch) {
  return findImportDuplicates(batch, templates_.findTemplateById(batch.templateId));
}

std::vector<std::size_t> CardService::findImportDuplicates(const CardImport& batch,
                                                           const std::optional<Template>& type) {
  if (batch.rows.empty()) throw std::invalid_argument{"There are no cards to import."};
  if (!type) throw std::out_of_range{"Template does not exist"};
  if (type->getRevision() != batch.templateRevision) {
    throw TemplateConflict{"The template changed. Reopen the import dialog and check the mapping."};
  }
  const auto& definitions = type->getFieldDefinitions();
  if (definitions.empty()) throw std::invalid_argument{"The template needs at least one field."};
  const auto& firstId = definitions.front().id;
  std::vector<std::string_view> values;
  values.reserve(batch.rows.size());
  for (const auto& row : batch.rows) {
    validateFieldsFor(*type, row.fields);
    const auto first = row.fields.find(firstId);
    values.push_back(first == row.fields.end() ? std::string_view{} : std::string_view{first->second});
    if (row.tags.contains("")) throw std::invalid_argument{"Tags must be nonempty."};
  }
  return repository_.findImportDuplicates(batch.deckId, batch.templateId, firstId, values);
}

std::size_t CardService::importCards(const CardImport& batch, const std::vector<std::size_t>& duplicates,
                                    const std::set<std::size_t>& allowedDuplicates) {
  if (!std::ranges::includes(duplicates, allowedDuplicates)) {
    throw std::invalid_argument{"Only flagged rows can be included as duplicates."};
  }
  auto transaction = repository_.beginTransaction();
  if (findImportDuplicates(batch, templates_.findTemplateById(batch.templateId, transaction)) != duplicates) {
    throw TemplateConflict{"The matching cards changed. Preview the import again."};
  }

  std::size_t created{};
  for (std::size_t i = 0; i < batch.rows.size(); ++i) {
    if (std::ranges::binary_search(duplicates, i) && !allowedDuplicates.contains(i)) continue;
    const auto& row = batch.rows[i];
    Card card{batch.deckId, batch.templateId};
    card.setFields(row.fields);
    card.setTags(row.tags);
    saveCard(card, transaction);
    ++created;
  }
  transaction.commit();
  return created;
}

Card CardService::getCardById(const Uuid& cardId) {
  auto card = repository_.findCardById(cardId);
  if (!card) throw std::out_of_range{"Card does not exist"};
  return std::move(*card);
}

std::vector<Card> CardService::getNextIntradayCards(std::int64_t deckId, TimestampSecs dayStart,
                                                       TimestampSecs dueThrough, bool allowReviews, std::int64_t limit) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findNextIntradayCards(deckId, dayStart, dueThrough, allowReviews, limit);
}

std::vector<Card> CardService::getNextScheduledCards(std::int64_t deckId, TimestampSecs dayStart,
                                                        TimestampSecs dayEnd, bool allowReviews, std::int64_t limit) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findNextScheduledCards(deckId, dayStart, dayEnd, allowReviews, limit);
}

std::vector<Card> CardService::getNextNewCards(std::int64_t deckId, std::int64_t limit) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findNextNewCards(deckId, limit);
}

std::vector<Card> CardService::getCardsByDeckId(std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  return repository_.findCardsByDeckId(deckId);
}

std::vector<Card> CardService::getCardsByTemplateId(std::int64_t templateId) {
  if (templateId <= 0) throw std::invalid_argument{"Template ID must be positive"};
  return repository_.findCardsByTemplateId(templateId);
}

Card CardService::moveCard(const Uuid& id, std::int64_t deckId) {
  if (deckId <= 0) throw std::invalid_argument{"Deck ID must be positive"};
  auto transaction = repository_.beginTransaction();
  auto card = getCardById(id);
  if (card.getDeckId() != deckId) {
    const auto modifiedAt = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    if (!repository_.moveCard(id, deckId, modifiedAt, transaction)) throw std::out_of_range{"Deck does not exist"};
    card.setDeckId(deckId);
    card.setDateModified(modifiedAt);
  }
  transaction.commit();
  return card;
}

Card CardService::updateCardContent(const Uuid& cardId, std::map<Uuid, std::string> fields,
                                    std::set<std::string> tags) {
  auto card = getCardById(cardId);
  validateFields(card.getTemplateId(), fields);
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
