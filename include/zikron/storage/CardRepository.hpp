#pragma once

#include <zikron/cards/Card.hpp>

namespace zikron::storage {

class SqliteDatabase;
class SqliteStatement;

class CardRepository {
public:
  enum class SaveError { None, MissingDeck, MissingCardType, InvalidField, Database };

  // The database must outlive this repository.
  explicit CardRepository(SqliteDatabase& database) noexcept;

  CardRepository(const CardRepository&) = delete;
  CardRepository& operator=(const CardRepository&) = delete;

  // Inserts or updates by UUID. Returns false on a SQLite or serialization error.
  bool saveCard(const zikron::cards::Card& card);
  std::optional<cards::Card> findCardById(const Uuid& id);
  // Ordered by creation timestamp, then UUID. Empty when no cards match.
  std::vector<cards::Card> findCardsByDeckId(std::int64_t deckId);
  std::vector<cards::Card> findCardsByCardTypeId(std::int64_t cardTypeId);

  const std::string& getLastError() const noexcept;
  SaveError getLastSaveError() const noexcept;

private:
  cards::Card readCard(SqliteStatement& statement);
  std::vector<cards::Card> findCards(const char* sql, std::int64_t id);

  SqliteDatabase& database_;
  std::string lastError_;
  SaveError lastSaveError_{SaveError::None};
};

}
