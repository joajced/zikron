#pragma once

#include <zikron/cards/Card.hpp>

namespace zikron::storage {

class SqliteDatabase;

class CardRepository {
public:
  enum class SaveError { None, MissingDeck, Database };

  // The database must outlive this repository.
  explicit CardRepository(SqliteDatabase& database) noexcept;

  CardRepository(const CardRepository&) = delete;
  CardRepository& operator=(const CardRepository&) = delete;

  // Inserts or updates by UUID. Returns false on a SQLite or serialization error.
  bool saveCard(const zikron::cards::Card& card);
  const std::string& getLastError() const noexcept;
  SaveError getLastSaveError() const noexcept;

private:
  SqliteDatabase& database_;
  std::string lastError_;
  SaveError lastSaveError_{SaveError::None};
};

}
