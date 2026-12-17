#include <zikron/persistence/ReviewHistoryRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

ReviewHistoryRepository::ReviewHistoryRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

std::optional<review::ReviewHistoryEntry> ReviewHistoryRepository::findEntry(
    const Uuid& id, const SqliteTransaction& transaction) {
  transaction.requireActiveFor(database_);
  auto statement = database_.prepare(
    "SELECT card_id, review_date, grade, previous_phase, completed_phase FROM review_history WHERE id=?1");
  statement.bindText(1, id.toString());
  if (!statement.step()) return std::nullopt;
  std::optional<review::ReviewPhase> completed;
  if (!statement.isNull(4)) completed = static_cast<review::ReviewPhase>(statement.columnInt64(4));
  review::ReviewHistoryEntry entry{Uuid::fromString(statement.columnText(0)),
    TimestampSecs{std::chrono::seconds{statement.columnInt64(1)}},
    static_cast<review::Grade>(statement.columnInt64(2)),
    static_cast<review::ReviewPhase>(statement.columnInt64(3)), completed};
  entry.setId(id);
  return entry;
}

void ReviewHistoryRepository::addEntry(const review::ReviewHistoryEntry& entry, const SqliteTransaction& transaction) {
  transaction.requireActiveFor(database_);
  auto statement = database_.prepare(R"sql(
    INSERT INTO review_history (id, card_id, review_date, grade, previous_phase, completed_phase)
    VALUES (?1, ?2, ?3, ?4, ?5, ?6)
  )sql");
  statement.bindText(1, entry.getId().toString());
  statement.bindText(2, entry.getCardId().toString());
  statement.bindInt64(3, entry.getReviewDate().time_since_epoch().count());
  statement.bindInt64(4, static_cast<std::int64_t>(entry.getGrade()));
  statement.bindInt64(5, static_cast<std::int64_t>(entry.getPreviousPhase()));
  if (const auto phase = entry.getCompletedPhase()) statement.bindInt64(6, static_cast<std::int64_t>(*phase));
  else statement.bindNull(6);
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

bool ReviewHistoryRepository::wasIntroducedToday(const Uuid& cardId, TimestampSecs dayStart, TimestampSecs reviewDate) {
  auto statement = database_.prepare(R"sql(
    SELECT previous_phase, review_date FROM review_history
    WHERE card_id=?1 AND review_date<=?2 AND previous_phase IN (0, 2)
    ORDER BY review_date DESC, id DESC LIMIT 1
  )sql");
  statement.bindText(1, cardId.toString());
  statement.bindInt64(2, reviewDate.time_since_epoch().count());
  return statement.step() && statement.columnInt64(0) == 0
    && statement.columnInt64(1) >= dayStart.time_since_epoch().count();
}

std::map<std::int64_t, review::DailyReviewProgress> ReviewHistoryRepository::countDailyProgress(
    TimestampSecs dayStart, TimestampSecs nextDayStart, std::optional<std::int64_t> deckId) {
  std::map<std::int64_t, review::DailyReviewProgress> result;
  auto completedSql = std::string{R"sql(
    SELECT c.deck_id, count(CASE WHEN h.completed_phase=0 THEN 1 END),
      count(CASE WHEN h.completed_phase=2 THEN 1 END)
    FROM review_history h JOIN cards c ON c.id=h.card_id
    WHERE h.review_date>=?1 AND h.review_date<?2 AND h.completed_phase IS NOT NULL
  )sql"};
  if (deckId) completedSql += " AND c.deck_id=?3";
  completedSql += " GROUP BY c.deck_id";
  auto completed = database_.prepare(completedSql.c_str());
  completed.bindInt64(1, dayStart.time_since_epoch().count());
  completed.bindInt64(2, nextDayStart.time_since_epoch().count());
  if (deckId) completed.bindInt64(3, *deckId);
  while (completed.step()) {
    auto& count = result[completed.columnInt64(0)];
    count.newCompleted = completed.columnInt64(1);
    count.dueCompleted = completed.columnInt64(2);
  }

  auto learningSql = std::string{R"sql(
    SELECT c.deck_id, count(*) FROM cards c
    WHERE c.review_phase=1 AND c.due_date<?2
      AND (SELECT h.previous_phase=0 AND h.review_date>=?1 FROM review_history h
           WHERE h.card_id=c.id AND h.review_date<?2 AND h.previous_phase IN (0, 2)
           ORDER BY h.review_date DESC, h.id DESC LIMIT 1)
  )sql"};
  if (deckId) learningSql += " AND c.deck_id=?3";
  learningSql += " GROUP BY c.deck_id";
  auto learning = database_.prepare(learningSql.c_str());
  learning.bindInt64(1, dayStart.time_since_epoch().count());
  learning.bindInt64(2, nextDayStart.time_since_epoch().count());
  if (deckId) learning.bindInt64(3, *deckId);
  while (learning.step()) result[learning.columnInt64(0)].newLearning = learning.columnInt64(1);
  return result;
}

}
