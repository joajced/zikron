#pragma once

#include <zikron/cards/CardService.hpp>
#include <zikron/persistence/ReviewHistoryRepository.hpp>
#include <zikron/review/Fsrs7.hpp>

namespace zikron::review {

struct ScheduledReview {
  Grade grade;
  MemoryState memoryState;
  TimestampSecs reviewDate;
  std::chrono::seconds interval;
  TimestampSecs dueDate;
};

/**
 * @brief Coordinates review session management and scheduling.
 */
class ReviewService {
public:
  ReviewService(cards::CardService& cardService,
                persistence::ReviewHistoryRepository& historyRepository,
                persistence::SqliteDatabase& database) noexcept;

  std::array<ScheduledReview, 4> calculateIntervals(const Uuid& cardId, TimestampSecs reviewDate) const;
  ScheduledReview submitReview(const Uuid& cardId, TimestampSecs reviewDate, Grade grade) const;

private:
  ScheduledReview calculateOutcome(const cards::Card& card, TimestampSecs reviewDate, Grade grade) const;

  cards::CardService& cardService_;
  persistence::ReviewHistoryRepository& reviewHistoryRepository_;
  persistence::SqliteDatabase& database_;
  Fsrs7 fsrs7_;

  // TODO: ReviewSession struct OR Make ReviewService once per session and add "session metadata" to its attributes
};

}
