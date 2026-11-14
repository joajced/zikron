#pragma once

#include <zikron/cards/Card.hpp>

struct sqlite3;

namespace zikron::storage {

class CardRepository {
public:
  enum class SaveError { None, MissingDeck, Database };

  explicit CardRepository(const std::filesystem::path& databasePath = "data/zikron.sqlite3");
  ~CardRepository();

  CardRepository(const CardRepository&) = delete;
  CardRepository& operator=(const CardRepository&) = delete;

  // Inserts or updates by UUID. Returns false on a SQLite or serialization error.
  bool saveCard(const zikron::cards::Card& card);
  const std::string& getLastError() const noexcept;
  SaveError getLastSaveError() const noexcept;

private:
  // Temporary bootstrap responsibilities; move out when storage grows.
  void createDatabase(const std::filesystem::path& databasePath);
  void createCardsTable();
  void execute(const char* sql);

  sqlite3* database_{nullptr};
  std::string lastError_;
  SaveError lastSaveError_{SaveError::None};
};

}
