#pragma once

#include <zikron/review/ReviewHistoryEntry.hpp>
#include <zikron/review/ReviewCounts.hpp>

namespace zikron::persistence {

class SqliteDatabase;
class SqliteTransaction;

class ReviewHistoryRepository {
public:
  explicit ReviewHistoryRepository(SqliteDatabase& database) noexcept;

  std::optional<review::ReviewHistoryEntry> findEntry(const Uuid& id, const SqliteTransaction& transaction);
  void addEntry(const review::ReviewHistoryEntry& entry, const SqliteTransaction& transaction);
  std::map<std::int64_t, review::DailyReviewUsage> countDailyUsage(
    TimestampSecs dayStart, TimestampSecs nextDayStart, std::optional<std::int64_t> deckId = std::nullopt);

  bool wasIntroducedToday(const Uuid& cardId, TimestampSecs dayStart, TimestampSecs reviewDate);
  std::map<std::int64_t, review::DailyReviewProgress> countDailyProgress(
    TimestampSecs dayStart, TimestampSecs nextDayStart, std::optional<std::int64_t> deckId = std::nullopt);

private:
  SqliteDatabase& database_;
};

}
