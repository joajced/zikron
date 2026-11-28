#pragma once

#include <zikron/review/ReviewHistoryEntry.hpp>

namespace zikron::persistence {

class SqliteDatabase;
class SqliteTransaction;

class ReviewHistoryRepository {
public:
  explicit ReviewHistoryRepository(SqliteDatabase& database) noexcept;

  void addEntry(const review::ReviewHistoryEntry& entry, const SqliteTransaction& transaction);

private:
  SqliteDatabase& database_;
};

}
