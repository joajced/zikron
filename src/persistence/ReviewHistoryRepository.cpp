#include <zikron/persistence/ReviewHistoryRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

ReviewHistoryRepository::ReviewHistoryRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

void ReviewHistoryRepository::addEntry(const review::ReviewHistoryEntry& entry, const SqliteTransaction& transaction) {
  transaction.requireActiveFor(database_);
  auto statement = database_.prepare(R"sql(
    INSERT INTO review_history (id, card_id, review_date, grade, previous_phase)
    VALUES (?1, ?2, ?3, ?4, ?5)
  )sql");
  statement.bindText(1, entry.getId().toString());
  statement.bindText(2, entry.getCardId().toString());
  statement.bindInt64(3, entry.getReviewDate().time_since_epoch().count());
  statement.bindInt64(4, static_cast<std::int64_t>(entry.getGrade()));
  statement.bindInt64(5, static_cast<std::int64_t>(entry.getPreviousPhase()));
  statement.execute();
}

std::map<std::int64_t, review::DailyReviewUsage> ReviewHistoryRepository::countDailyUsage(
    TimestampSecs dayStart, TimestampSecs nextDayStart, std::optional<std::int64_t> deckId) {
  auto sql = std::string{R"sql(
    SELECT c.deck_id, count(CASE WHEN h.previous_phase=0 THEN 1 END), count(*)
    FROM review_history h JOIN cards c ON c.id=h.card_id
    WHERE h.review_date>=?1 AND h.review_date<?2 AND h.previous_phase IN (0, 2)
  )sql"};
  if (deckId) sql += " AND c.deck_id=?3";
  sql += " GROUP BY c.deck_id";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, dayStart.time_since_epoch().count());
  statement.bindInt64(2, nextDayStart.time_since_epoch().count());
  if (deckId) statement.bindInt64(3, *deckId);
  std::map<std::int64_t, review::DailyReviewUsage> result;
  while (statement.step()) {
    result.emplace(statement.columnInt64(0), review::DailyReviewUsage{statement.columnInt64(1), statement.columnInt64(2)});
  }
  return result;
}

}
