#include <zikron/persistence/ReviewHistoryRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

ReviewHistoryRepository::ReviewHistoryRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

void ReviewHistoryRepository::addEntry(const review::ReviewHistoryEntry& entry, const SqliteTransaction& transaction) {
  transaction.requireActiveFor(database_);
  auto statement = database_.prepare(R"sql(
    INSERT INTO review_history (id, card_id, review_date, grade)
    VALUES (?1, ?2, ?3, ?4)
  )sql");
  statement.bindText(1, entry.getId().toString());
  statement.bindText(2, entry.getCardId().toString());
  statement.bindInt64(3, entry.getReviewDate().time_since_epoch().count());
  statement.bindInt64(4, static_cast<std::int64_t>(entry.getGrade()));
  statement.execute();
}

}
