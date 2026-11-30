#include <zikron/review/ReviewService.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>
#include <ctime>

namespace zikron::review {

ReviewService::ReviewService(cards::CardService& cardService,
                             persistence::ReviewHistoryRepository& historyRepository,
                             persistence::SqliteDatabase& database) noexcept
  : cardService_{cardService}
  , reviewHistoryRepository_{historyRepository}
  , database_{database}
{}

std::map<std::int64_t, ReviewCounts> ReviewService::getDeckReviewCounts(TimestampSecs now) const {
  const auto timestamp = std::chrono::system_clock::to_time_t(now);
  std::tm localDate{};
  if (!localtime_r(&timestamp, &localDate)) {
    throw std::runtime_error{"Cannot determine the local review day"};
  }
  ++localDate.tm_mday;
  localDate.tm_hour = 0;
  localDate.tm_min = 0;
  localDate.tm_sec = 0;
  localDate.tm_isdst = -1;
  const auto midnight = std::mktime(&localDate);
  if (midnight == -1) throw std::runtime_error{"Cannot determine the next local midnight"};
  const auto dueBefore = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::from_time_t(midnight));
  return cardService_.getReviewCounts(dueBefore);
}

std::optional<cards::Card> ReviewService::getNextCard(std::int64_t deckId, TimestampSecs now) const {
  if (auto card = cardService_.getNextDueCard(deckId, now)) {
    return card;
  }
  return cardService_.getNextNewCard(deckId);
}

std::array<ScheduledReview, 4> ReviewService::calculateIntervals(const Uuid& cardId, const TimestampSecs reviewDate) const {
  const cards::Card card{cardService_.getCardById(cardId)};

  return {
    calculateOutcome(card, reviewDate, Grade::Again),
    calculateOutcome(card, reviewDate, Grade::Hard),
    calculateOutcome(card, reviewDate, Grade::Good),
    calculateOutcome(card, reviewDate, Grade::Easy)
  };
}

ScheduledReview ReviewService::submitReview(const Uuid& cardId, const TimestampSecs reviewDate, const Grade grade,
                                             const std::optional<ReviewPrecondition> precondition) const {
  auto transaction{database_.beginTransaction()};
  cards::Card card{cardService_.getCardById(cardId)};

  const auto lastReviewDate = card.getLastReviewDate();
  if (precondition && (precondition->lastReviewDate != lastReviewDate
                       || (lastReviewDate && reviewDate <= *lastReviewDate))) {
    throw StaleReviewError{"This card's review state has changed. Refresh and try again."};
  }

  if (card.getMemoryState().has_value() != card.getLastReviewDate().has_value()) {
    throw std::logic_error{"Card memory state and last review date must both be present or absent"};
  }

  const ScheduledReview result{calculateOutcome(card, reviewDate, grade)};
  const auto previousPhase = card.getReviewPhase();
  auto phase = ReviewPhase::Review;
  if (grade == Grade::Again
      || (previousPhase != ReviewPhase::Review && grade != Grade::Easy
          && result.interval < std::chrono::hours{24})) {
    phase = (previousPhase == ReviewPhase::New || previousPhase == ReviewPhase::Learning)
      ? ReviewPhase::Learning : ReviewPhase::Relearning;
  }
  card.setReviewPhase(phase);
  card.setMemoryState(result.memoryState);
  card.setLastReviewDate(reviewDate);
  card.setDueDate(result.dueDate);

  cardService_.saveCard(card, transaction);
  reviewHistoryRepository_.addEntry(ReviewHistoryEntry{cardId, reviewDate, grade}, transaction);
  transaction.commit();

  return result;
}

ScheduledReview ReviewService::calculateOutcome(const cards::Card& card, const TimestampSecs reviewDate, const Grade grade) const {
  double elapsedDays{0.0};

  if (const auto lastReviewDate = card.getLastReviewDate()) {
    if (*lastReviewDate > reviewDate) {
      throw std::invalid_argument{"Review time cannot precede the last review date"};
    }

    // Widen before subtraction to avoid overflowing the timestamp representation.
    const double elapsedSeconds{
      static_cast<double>(reviewDate.time_since_epoch().count()) - static_cast<double>(lastReviewDate->time_since_epoch().count())
    };

    elapsedDays = elapsedSeconds / 86400.0; // TODO: Remove magic number
  }

  const FsrsOutcome result{fsrs7_.calculateOutcome(card.getMemoryState(), elapsedDays, grade)};

  const auto interval{
    std::max(std::chrono::seconds{1},
    std::chrono::ceil<std::chrono::seconds>(
      std::chrono::duration<double, std::ratio<86400>>{result.interval}))
  };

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

}
