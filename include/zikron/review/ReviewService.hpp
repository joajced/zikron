#pragma once

#include <zikron/persistence/CardRepository.hpp>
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
 * @brief Coordinates review calculations and saving the selected answer.
 *
 * The repository must outlive the service. The caller supplies the session's
 * configured FSRS model for each operation.
 */
class ReviewService {
public:
  explicit ReviewService(persistence::CardRepository& cardRepository) noexcept;

  std::array<ScheduledReview, 4> calculateIntervals(const Uuid& cardId, const Fsrs7& fsrs, TimestampSecs reviewDate) const;
  ScheduledReview submitReview(const Uuid& cardId, const Fsrs7& fsrs, TimestampSecs reviewDate, Grade grade);

private:
  cards::Card loadCard(const Uuid& cardId) const;
  ScheduledReview calculateOutcome(const cards::Card& card, const Fsrs7& fsrs, TimestampSecs reviewDate, Grade grade) const;

  persistence::CardRepository& cardRepository_;
};

}
