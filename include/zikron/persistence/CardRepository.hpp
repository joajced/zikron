#pragma once

#include <zikron/cards/Card.hpp>
#include <zikron/cards/CardBrowse.hpp>
#include <zikron/review/ReviewCounts.hpp>

namespace zikron::persistence {

class SqliteDatabase;
class SqliteStatement;
class SqliteTransaction;

class CardRepository {
public:
  enum class SaveError { None, MissingDeck, MissingTemplate, InvalidField, Database };

  // The database must outlive this repository.
  explicit CardRepository(SqliteDatabase& database) noexcept;

  CardRepository(const CardRepository&) = delete;
  CardRepository& operator=(const CardRepository&) = delete;

  // Inserts or updates by UUID. Returns false on a SQLite or serialization error.
  bool saveCard(zikron::cards::Card& card);
  bool saveCard(zikron::cards::Card& card, const SqliteTransaction& transaction);
  SqliteTransaction beginTransaction();
  std::vector<std::size_t> findImportDuplicates(std::int64_t deckId, std::int64_t templateId,
                                                const Uuid& fieldId, std::span<const std::string_view> values);
  std::optional<cards::Card> findCardById(const Uuid& id);
  std::vector<cards::Card> findNextIntradayCards(std::int64_t deckId, TimestampSecs dayStart,
                                                TimestampSecs dueThrough, bool allowReviews, std::int64_t limit);
  std::vector<cards::Card> findNextScheduledCards(std::int64_t deckId, TimestampSecs dayStart,
                                                 TimestampSecs dayEnd, bool allowReviews, std::int64_t limit);
  std::vector<cards::Card> findNextNewCards(std::int64_t deckId, std::int64_t limit);
  // Ordered by creation timestamp, then UUID. Empty when no cards match.
  std::vector<cards::Card> findCardsByDeckId(std::int64_t deckId);
  std::vector<cards::Card> findCardsByTemplateId(std::int64_t templateId);

  std::map<std::int64_t, review::ReviewCounts> countCardsForReview(TimestampSecs dueBefore, std::optional<std::int64_t> deckId = std::nullopt);
  cards::CardPage browseCards(const cards::BrowseQuery& query);
  bool moveCard(const Uuid& id, std::int64_t deckId, TimestampSecs modifiedAt, const SqliteTransaction& transaction);
  bool deleteCard(const Uuid& id);
  std::vector<Uuid> findMatchingCardIds(const cards::BrowseQuery& query, const std::set<Uuid>& excludedIds);
  std::int64_t deleteCards(const std::vector<Uuid>& ids);
  std::int64_t addTagsToCards(const std::vector<Uuid>& ids, const std::set<std::string>& tags);
  std::vector<std::string> findTags();
  const std::string& getLastError() const noexcept;
  SaveError getLastSaveError() const noexcept;

private:
  cards::Card readCard(const SqliteStatement& statement);
  std::vector<cards::Card> findCards(const char* sql, std::int64_t id);

  SqliteDatabase& database_;
  std::string lastError_;
  SaveError lastSaveError_;
};

}
