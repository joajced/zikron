#pragma once

#include <zikron/cards/CardService.hpp>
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
  explicit ReviewService(cards::CardService& cardService) noexcept;

  std::array<ScheduledReview, 4> calculateIntervals(const Uuid& cardId, const Fsrs7& fsrs, TimestampSecs reviewDate) const;
  ScheduledReview submitReview(const Uuid& cardId, const Fsrs7& fsrs, TimestampSecs reviewDate, Grade grade) const;

private:
  ScheduledReview calculateOutcome(const cards::Card& card, const Fsrs7& fsrs, TimestampSecs reviewDate, Grade grade) const;

  cards::CardService& cardService_;
};

}
