#pragma once

#include <zikron/cards/CardImport.hpp>
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/TemplateRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  CardService(persistence::CardRepository& repository, persistence::TemplateRepository& templates) noexcept;

  /**
   * @brief Create a card in the specified deck with an existing template.
   */
  Card createCard(std::int64_t deckId, std::int64_t templateId,
                  std::map<Uuid, std::string> fields, std::set<std::string> tags);
  std::vector<std::size_t> previewImport(const CardImport& batch);
  std::size_t importCards(const CardImport& batch, const std::vector<std::size_t>& duplicates,
                          const std::set<std::size_t>& allowedDuplicates);
  std::map<std::int64_t, review::ReviewCounts> getReviewCounts(TimestampSecs dueBefore, std::optional<std::int64_t> deckId = std::nullopt);
  CardPage browseCards(const BrowseQuery& query);
  void deleteCard(const Uuid& id);
  std::vector<Uuid> getMatchingCardIds(const BrowseQuery& query, const std::set<Uuid>& excludedIds);
  std::int64_t deleteCards(const std::vector<Uuid>& ids);
  std::int64_t addTagsToCards(const std::vector<Uuid>& ids, const std::set<std::string>& tags);
  std::vector<std::string> getTags();
  Card getCardById(const Uuid& cardId);
  std::vector<Card> getNextIntradayCards(std::int64_t deckId, TimestampSecs dayStart,
                                         TimestampSecs dueThrough, bool allowReviews, std::int64_t limit);
  std::vector<Card> getNextScheduledCards(std::int64_t deckId, TimestampSecs dayStart,
                                          TimestampSecs dayEnd, bool allowReviews, std::int64_t limit);
  std::vector<Card> getNextNewCards(std::int64_t deckId, std::int64_t limit);
  void saveCard(Card& card);
  void saveCard(Card& card, const persistence::SqliteTransaction& transaction);
  std::vector<Card> getCardsByDeckId(std::int64_t deckId);
  std::vector<Card> getCardsByTemplateId(std::int64_t templateId);
  // Replaces both collections; omitted entries are removed.
  Card moveCard(const Uuid& id, std::int64_t deckId);
  Card updateCardContent(const Uuid& cardId, std::map<Uuid, std::string> fields,
                         std::set<std::string> tags);

private:
  std::vector<std::size_t> findImportDuplicates(const CardImport& batch, const std::optional<Template>& type);
  void checkSaveResult(bool saved) const;
  void validateFields(std::int64_t templateId, const std::map<Uuid, std::string>& fields);

  zikron::persistence::CardRepository& repository_;
  zikron::persistence::TemplateRepository& templates_;
};

}
