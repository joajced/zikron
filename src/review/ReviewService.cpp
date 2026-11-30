#include <zikron/review/ReviewService.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>
#include <ctime>

namespace zikron::review {
namespace {

constexpr std::chrono::minutes learnAheadLimit{20};

struct ReviewDay {
  TimestampSecs start;
  TimestampSecs end;
};

ReviewDay reviewDay(TimestampSecs now) {
  const auto timestamp = std::chrono::system_clock::to_time_t(now);
  std::tm localDate{};
  if (!localtime_r(&timestamp, &localDate)) {
    throw std::runtime_error{"Cannot determine the local review day"};
  }
  localDate.tm_hour = localDate.tm_min = localDate.tm_sec = 0;
  localDate.tm_isdst = -1;
  auto nextDate = localDate;
  ++nextDate.tm_mday;
  const auto start = std::mktime(&localDate);
  const auto end = std::mktime(&nextDate);
  if (start == -1 || end == -1) throw std::runtime_error{"Cannot determine review day boundaries"};
  using Clock = std::chrono::system_clock;
  return {std::chrono::floor<std::chrono::seconds>(Clock::from_time_t(start)),
          std::chrono::floor<std::chrono::seconds>(Clock::from_time_t(end))};
}

struct DailyBudget {
  std::int64_t newCards;
  std::int64_t reviews;
};

DailyBudget remainingBudget(const decks::DeckOptionsGroup& options, DailyReviewUsage used,
                            std::int64_t dueToday) {
  const auto reviews = std::max<std::int64_t>(0, options.maximumReviewsPerDay - used.reviews);
  const auto newCards = std::max<std::int64_t>(0, options.newCardsPerDay - used.newCards);
  return {std::min(newCards, std::max<std::int64_t>(0, reviews - dueToday)), reviews};
}

}


ReviewService::ReviewService(cards::CardService& cardService, decks::DeckService& deckService,
                             persistence::ReviewHistoryRepository& historyRepository,
                             persistence::SqliteDatabase& database) noexcept
  : cardService_{cardService}
  , deckService_{deckService}
  , reviewHistoryRepository_{historyRepository}
  , database_{database}
{}

std::map<std::int64_t, ReviewCounts> ReviewService::getDeckReviewCounts(TimestampSecs now) const {
  const auto day = reviewDay(now);
  auto counts = cardService_.getReviewCounts(day.end);
  const auto options = deckService_.getAllDeckOptions();
  auto usage = reviewHistoryRepository_.countDailyUsage(day.start, day.end);
  for (auto& [id, count] : counts) {
    const auto budget = remainingBudget(options.at(id), usage[id], count.due);
    count.newCards = std::min(count.newCards, budget.newCards);
    count.due = std::min(count.due, budget.reviews);
  }
  return counts;
}

std::optional<cards::Card> ReviewService::getNextCard(std::int64_t deckId, TimestampSecs now) const {
  const auto options = deckService_.getDeckOptions(deckId);
  const auto day = reviewDay(now);
  const auto counts = cardService_.getReviewCounts(day.end, deckId);
  auto usage = reviewHistoryRepository_.countDailyUsage(day.start, day.end, deckId);
  const auto budget = remainingBudget(options, usage[deckId], counts.at(deckId).due);
  const bool allowReviews = budget.reviews > 0;

  if (auto card = cardService_.getNextIntradayCard(deckId, day.start, now, allowReviews)) {
    return card;
  }
  if (auto card = cardService_.getNextScheduledCard(deckId, day.start, day.end, allowReviews)) {
    return card;
  }
  if (budget.newCards > 0) {
    if (auto card = cardService_.getNextNewCard(deckId)) return card;
  }

  const auto learnAheadThrough = std::min(now + learnAheadLimit, day.end - std::chrono::seconds{1});
  return cardService_.getNextIntradayCard(deckId, day.start, learnAheadThrough, allowReviews);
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

  const auto previousPhase = card.getReviewPhase();
  if (previousPhase != ReviewPhase::Learning) {
    const auto deckId = card.getDeckId();
    const auto options = deckService_.getDeckOptions(deckId);
    const auto day = reviewDay(reviewDate);
    auto usage = reviewHistoryRepository_.countDailyUsage(day.start, day.end, deckId);
    const auto counts = cardService_.getReviewCounts(day.end, deckId);
    const auto budget = remainingBudget(options, usage[deckId], counts.at(deckId).due);
    if ((previousPhase == ReviewPhase::New && budget.newCards == 0)
        || (previousPhase == ReviewPhase::Review && budget.reviews == 0)) {
      throw ReviewLimitError{"Daily review limit reached. Refresh to continue."};
    }
  }
  const ScheduledReview result{calculateOutcome(card, reviewDate, grade)};
  auto phase = ReviewPhase::Review;
  if (grade == Grade::Again
      || (previousPhase != ReviewPhase::Review && grade != Grade::Easy
          && result.interval < std::chrono::hours{24})) {
    phase = ReviewPhase::Learning;
  }
  card.setReviewPhase(phase);
  card.setMemoryState(result.memoryState);
  card.setLastReviewDate(reviewDate);
  card.setDueDate(result.dueDate);

  cardService_.saveCard(card, transaction);
  reviewHistoryRepository_.addEntry(ReviewHistoryEntry{cardId, reviewDate, grade, previousPhase}, transaction);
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
