#pragma once

#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/CardTypeRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  CardService(persistence::CardRepository& repository, persistence::CardTypeRepository& cardTypes) noexcept;

  /**
   * @brief Create a card in the specified deck with an existing card type.
   */
  Card createCard(std::int64_t deckId, std::int64_t cardTypeId,
                  std::map<Uuid, std::string> fields, std::set<std::string> tags);
  std::map<std::int64_t, review::ReviewCounts> getReviewCounts(TimestampSecs dueBefore, std::optional<std::int64_t> deckId = std::nullopt);
  CardPage browseCards(const BrowseQuery& query);
  void deleteCard(const Uuid& id);
  std::vector<Uuid> getMatchingCardIds(const BrowseQuery& query, const std::set<Uuid>& excludedIds);
  std::int64_t deleteCards(const std::vector<Uuid>& ids);
  std::int64_t addTagsToCards(const std::vector<Uuid>& ids, const std::set<std::string>& tags);
  std::vector<std::string> getTags();
  Card getCardById(const Uuid& cardId);
  std::optional<Card> getNextIntradayCard(std::int64_t deckId, TimestampSecs dayStart,
                                         TimestampSecs dueThrough, bool allowReviews);
  std::optional<Card> getNextScheduledCard(std::int64_t deckId, TimestampSecs dayStart,
                                          TimestampSecs dayEnd, bool allowReviews);
  std::optional<Card> getNextNewCard(std::int64_t deckId);
  void saveCard(Card& card);
  void saveCard(Card& card, const persistence::SqliteTransaction& transaction);
  std::vector<Card> getCardsByDeckId(std::int64_t deckId);
  std::vector<Card> getCardsByCardTypeId(std::int64_t cardTypeId);
  // Replaces both collections; omitted entries are removed.
  Card updateCardContent(const Uuid& cardId, std::map<Uuid, std::string> fields,
                         std::set<std::string> tags);

private:
  void checkSaveResult(bool saved) const;
  void validateFields(std::int64_t cardTypeId, const std::map<Uuid, std::string>& fields);

  zikron::persistence::CardRepository& repository_;
  zikron::persistence::CardTypeRepository& cardTypes_;
};

}
