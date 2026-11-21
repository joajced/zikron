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
  explicit ReviewService(persistence::CardRepository& repository) noexcept;

  /**
   * @brief Calculates outcomes once per possible answer using the same saved card.
   *
   * Results are ordered Again, Hard, Good, Easy. This operation does not save changes.
   */
  std::array<ScheduledReview, 4> calculateIntervals(
    const Uuid& cardId, const Fsrs7& fsrs, TimestampSecs reviewDate) const;

  /**
   * @brief Calculates and saves the selected grade's state and review dates.
   */
  ScheduledReview submitReview(const Uuid& cardId, const Fsrs7& fsrs,
                               TimestampSecs reviewDate, Grade grade);

private:
  cards::Card loadCard(const Uuid& cardId) const;
  ScheduledReview calculateOutcome(const cards::Card& card, const Fsrs7& fsrs,
                                    TimestampSecs reviewDate, Grade grade) const;

  persistence::CardRepository& repository_;
};

}
