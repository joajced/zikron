#include <zikron/review/ReviewService.hpp>

namespace zikron::review {

ReviewService::ReviewService(persistence::CardRepository& repository) noexcept
  : repository_{repository}
{}

cards::Card ReviewService::loadCard(const Uuid& cardId) const {
  auto card = repository_.findCardById(cardId);
  if (!card) throw std::out_of_range{"Card does not exist"};
  if (card->getMemoryState().has_value() != card->getLastReviewDate().has_value()) {
    throw std::logic_error{"Card memory state and last review date must both be present or absent"};
  }
  return std::move(*card);
}

std::array<ScheduledReview, 4> ReviewService::calculateIntervals(
    const Uuid& cardId, const Fsrs7& fsrs, const TimestampSecs reviewDate) const {
  const auto card = loadCard(cardId);
  return {
    calculateOutcome(card, fsrs, reviewDate, Grade::Again),
    calculateOutcome(card, fsrs, reviewDate, Grade::Hard),
    calculateOutcome(card, fsrs, reviewDate, Grade::Good),
    calculateOutcome(card, fsrs, reviewDate, Grade::Easy)
  };
}

ScheduledReview ReviewService::calculateOutcome(const cards::Card& card, const Fsrs7& fsrs,
                                                const TimestampSecs reviewDate, const Grade grade) const {
  double elapsedDays{0.0};
  if (const auto lastReviewDate = card.getLastReviewDate()) {
    if (*lastReviewDate > reviewDate) {
      throw std::invalid_argument{"Review time cannot precede the last review date"};
    }
    // Widen before subtraction to avoid overflowing the timestamp representation.
    const double elapsedSeconds{
      static_cast<double>(reviewDate.time_since_epoch().count())
      - static_cast<double>(lastReviewDate->time_since_epoch().count())};
    elapsedDays = elapsedSeconds / 86400.0;
  }

  const auto result = fsrs.calculateOutcome(card.getMemoryState(), elapsedDays, grade);
  const auto interval = std::max(std::chrono::seconds{1},
    std::chrono::ceil<std::chrono::seconds>(
      std::chrono::duration<double, std::ratio<86400>>{result.interval}));
  if (reviewDate > TimestampSecs::max() - interval) {
    throw std::overflow_error{"Scheduled due date exceeds the timestamp range"};
  }
  return {
    .grade = grade,
    .memoryState = result.memoryState,
    .reviewDate = reviewDate,
    .interval = interval,
    .dueDate = reviewDate + interval
  };
}

ScheduledReview ReviewService::submitReview(const Uuid& cardId, const Fsrs7& fsrs,
                                           const TimestampSecs reviewDate, const Grade grade) {
  auto card = loadCard(cardId);
  const auto result = calculateOutcome(card, fsrs, reviewDate, grade);
  card.setMemoryState(result.memoryState);
  card.setLastReviewDate(reviewDate);
  card.setDueDate(result.dueDate);
  card.setDateModified(reviewDate);
  if (!repository_.saveCard(card)) {
    throw std::runtime_error{repository_.getLastError()};
  }
  return result;
}

}
