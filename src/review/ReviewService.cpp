#include <zikron/review/ReviewService.hpp>
#include <zikron/review/ReviewSettings.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>
#include <ctime>

namespace zikron::review {
namespace {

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

std::map<std::int64_t, ReviewCounts> ReviewService::getDeckReviewCounts(
    TimestampSecs now, std::optional<std::int64_t> deckId) const {
  const auto day = reviewDay(now);
  auto counts = cardService_.getReviewCounts(day.end, deckId);
  const auto options = deckId
    ? std::map<std::int64_t, decks::DeckOptionsGroup>{{*deckId, deckService_.getDeckOptions(*deckId)}}
    : deckService_.getAllDeckOptions();
  auto usage = reviewHistoryRepository_.countDailyUsage(day.start, day.end, deckId);
  auto progress = reviewHistoryRepository_.countDailyProgress(day.start, day.end, deckId);
  for (auto& [id, count] : counts) {
    const auto budget = remainingBudget(options.at(id), usage[id], count.due);
    const auto& completed = progress[id];
    count.newCards = std::min(count.newCards, budget.newCards);
    count.due = std::min(count.due, budget.reviews);
    count.newCompleted = completed.newCompleted;
    count.dueCompleted = completed.dueCompleted;
    count.newTotal = count.newCompleted + count.newCards + completed.newLearning;
    count.dueTotal = count.dueCompleted + count.due + count.learning - completed.newLearning;
  }
  return counts;
}

std::optional<cards::Card> ReviewService::getNextCard(std::int64_t deckId, TimestampSecs now) const {
  auto batch = getReviewBatch(deckId, now, 1);
  if (batch.empty()) return std::nullopt;
  return std::move(batch.front());
}

std::vector<cards::Card> ReviewService::getReviewBatch(std::int64_t deckId, TimestampSecs now, std::int64_t limit,
                                                       std::optional<Uuid> displayedCard) const {
  if (limit < 1 || limit > 11) throw std::invalid_argument{"Invalid review batch size"};
  const auto options = deckService_.getDeckOptions(deckId);
  const auto day = reviewDay(now);
  auto dueToday = cardService_.getReviewCounts(day.end, deckId).at(deckId).due;
  auto used = reviewHistoryRepository_.countDailyUsage(day.start, day.end, deckId)[deckId];
  const auto allowReviews = [&] { return remainingBudget(options, used, dueToday).reviews > 0; };

  std::vector<cards::Card> batch;
  const auto append = [&](cards::Card card) {
    switch (card.getReviewPhase()) {
      case ReviewPhase::Review:
        ++used.reviews;
        --dueToday;
        break;
      case ReviewPhase::New:
        ++used.reviews;
        ++used.newCards;
        break;
      case ReviewPhase::Learning:
        break;
    }
    batch.push_back(std::move(card));
  };

  // Give the question already on screen its place before allocating the rest
  // of today's budget. A newly due repeat can then be picked to follow it.
  if (displayedCard) {
    try {
      auto card = cardService_.getCardById(*displayedCard);
      const auto phase = card.getReviewPhase();
      const auto due = card.getDueDate();
      const auto lastReview = card.getLastReviewDate();
      const bool scheduled = due && *due < day.end
        && (!lastReview || *lastReview < day.start || *due <= now);
      const bool available = phase == ReviewPhase::New
        ? !due && remainingBudget(options, used, dueToday).newCards > 0
        : scheduled && (phase == ReviewPhase::Learning || allowReviews());
      if (card.getDeckId() == deckId && available) append(std::move(card));
    } catch (const std::out_of_range&) {
      // The card may have been deleted by another client.
    }
  }
  const bool keptDisplayed = !batch.empty();
  const auto slots = [&] { return limit - std::ssize(batch); };
  const auto queryLimit = [&] { return slots() + keptDisplayed; };
  const auto appendCandidates = [&](std::vector<cards::Card> candidates) {
    for (auto& card : candidates) {
      if (slots() == 0) break;
      if (std::ranges::find(batch, card.getId(), &cards::Card::getId) != batch.end()) continue;
      if (card.getReviewPhase() == ReviewPhase::Review && !allowReviews()) continue;
      if (card.getReviewPhase() == ReviewPhase::New && remainingBudget(options, used, dueToday).newCards == 0) break;
      append(std::move(card));
    }
  };
  const auto appendGroup = [&](auto query) {
    if (slots() == 0) return;
    const bool includedReviews = allowReviews();
    appendCandidates(query(includedReviews, queryLimit()));
    // A block of ordinary reviews can fill the query limit even if the
    // budget only admits a few. Fetch learning cards from this group first.
    if (slots() > 0 && includedReviews && !allowReviews()) {
      appendCandidates(query(false, limit));
    }
  };
  appendGroup([&](bool reviews, std::int64_t count) {
    return cardService_.getNextIntradayCards(deckId, day.start, now, reviews, count);
  });
  appendGroup([&](bool reviews, std::int64_t count) {
    return cardService_.getNextScheduledCards(deckId, day.start, day.end, reviews, count);
  });
  const auto newSlots = std::min<std::int64_t>(slots(), remainingBudget(options, used, dueToday).newCards);
  if (newSlots > 0) appendCandidates(cardService_.getNextNewCards(deckId, newSlots + keptDisplayed));
  if (batch.empty()) {
    const auto through = std::min(now + DEFAULT_LEARN_AHEAD_LIMIT, day.end - std::chrono::seconds{1});
    batch = cardService_.getNextIntradayCards(deckId, day.start, through, allowReviews(), 1);
  }
  return batch;
}

std::array<ScheduledReview, 4> ReviewService::calculateIntervals(const Uuid& cardId, const TimestampSecs reviewDate) const {
  const cards::Card card{cardService_.getCardById(cardId)};

  return calculateOutcomes(card, reviewDate);
}

ScheduledReview ReviewService::submitReview(const Uuid& cardId, const TimestampSecs reviewDate, const Grade grade,
                                             const std::optional<ReviewPrecondition> precondition,
                                             const std::optional<std::int64_t> expectedDeckId,
                                             const std::optional<Uuid> reviewId) const {
  auto transaction{database_.beginTransaction()};
  if (reviewId) {
    if (const auto entry = reviewHistoryRepository_.findEntry(*reviewId, transaction)) {
      if (entry->getCardId() != cardId || entry->getGrade() != grade) {
        throw StaleReviewError{"This review ID was already used for a different answer"};
      }
      ScheduledReview receipt{};
      receipt.grade = entry->getGrade();
      receipt.reviewDate = entry->getReviewDate();
      receipt.completedPhase = entry->getCompletedPhase();
      receipt.replayed = true;
      transaction.commit();
      return receipt;
    }
  }
  cards::Card card{cardService_.getCardById(cardId)};

  if (expectedDeckId && *expectedDeckId != card.getDeckId()) {
    throw StaleReviewError{"This card moved to another deck. Refresh to continue."};
  }
  const auto lastReviewDate = card.getLastReviewDate();
  if (precondition && precondition->lastReviewDate != lastReviewDate) {
    throw StaleReviewError{"This card's review state has changed. Refresh and try again."};
  }
  if (precondition && lastReviewDate && reviewDate <= *lastReviewDate) {
    // Learn-ahead can immediately return the card just answered. Preserve the
    // strictly increasing timestamp and let a keyed submission wait a second.
    if (reviewId && reviewDate == *lastReviewDate) {
      throw ReviewTooSoonError{"Wait a moment before rating this card again"};
    }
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
  if (grade < Grade::Again || grade > Grade::Easy) throw FsrsValidationError{"Invalid grade"};
  const auto outcomes = calculateOutcomes(card, reviewDate);
  auto result = outcomes.at(static_cast<std::size_t>(grade) - 1);
  if (result.nextPhase == ReviewPhase::Review) {
    const auto day = reviewDay(reviewDate);
    const bool newCompletion = previousPhase == ReviewPhase::New
      || (previousPhase == ReviewPhase::Learning
          && reviewHistoryRepository_.wasIntroducedToday(cardId, day.start, reviewDate));
    result.completedPhase = newCompletion ? ReviewPhase::New : ReviewPhase::Review;
  }
  card.setReviewPhase(result.nextPhase);
  if (result.learningStep) card.setLearningStep(*result.learningStep);
  card.setMemoryState(result.memoryState);
  card.setLastReviewDate(reviewDate);
  card.setDueDate(result.dueDate);

  cardService_.saveCard(card, transaction);
  ReviewHistoryEntry entry{cardId, reviewDate, grade, previousPhase, result.completedPhase};
  if (reviewId) entry.setId(*reviewId);
  reviewHistoryRepository_.addEntry(entry, transaction);
  transaction.commit();

  return result;
}

std::array<ScheduledReview, 4> ReviewService::calculateOutcomes(const cards::Card& card, const TimestampSecs reviewDate) const {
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

  using namespace std::chrono;
  if (reviewDate > TimestampSecs::max() - MIN_REVIEW_INTERVAL) {
    throw std::overflow_error{"Scheduled due date exceeds the timestamp range"};
  }
  const auto minimumInterval = std::max(MIN_REVIEW_INTERVAL, reviewDay(reviewDate).end - reviewDate);
  const auto phase = card.getReviewPhase();
  const auto step = card.getLearningStep().value_or(0);
  if (step < 0 || static_cast<std::size_t>(step) >= DEFAULT_LEARNING_STEPS.size()) {
    throw std::logic_error{"Learning step is outside the configured sequence"};
  }

  std::array<ScheduledReview, 4> outcomes{};
  for (std::size_t i = 0; i < outcomes.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto model = fsrs7_.calculateOutcome(card.getMemoryState(), elapsedDays, grade);
    auto& outcome = outcomes.at(i);
    outcome.grade = grade;
    outcome.memoryState = model.memoryState;
    outcome.reviewDate = reviewDate;
    outcome.interval = std::max(minimumInterval, ceil<seconds>(duration<double, std::ratio<86400>>{model.interval}));
    outcome.nextPhase = ReviewPhase::Review;
  }

  auto& again = outcomes.at(0);
  auto& hard = outcomes.at(1);
  auto& good = outcomes.at(2);
  auto& easy = outcomes.at(3);
  const auto assignStep = [](ScheduledReview& outcome, std::int32_t index, seconds interval) {
    outcome.nextPhase = ReviewPhase::Learning;
    outcome.learningStep = index;
    outcome.interval = interval;
  };
  assignStep(again, 0, DEFAULT_LEARNING_STEPS.front());

  if (phase == ReviewPhase::Review) {
    good.interval = std::max(good.interval, hard.interval + MIN_REVIEW_INTERVAL);
  } else {
    const auto current = static_cast<std::size_t>(step);
    const auto next = current + 1;
    auto hardInterval = DEFAULT_LEARNING_STEPS.at(current);
    if (current == 0 && next < DEFAULT_LEARNING_STEPS.size()) {
      hardInterval = (hardInterval + DEFAULT_LEARNING_STEPS.at(next)) / 2;
    }
    assignStep(hard, step, hardInterval);
    if (next < DEFAULT_LEARNING_STEPS.size()) {
      assignStep(good, static_cast<std::int32_t>(next), DEFAULT_LEARNING_STEPS.at(next));
    }
  }

  if (good.nextPhase == ReviewPhase::Review) {
    easy.interval = std::max(easy.interval, good.interval + MIN_REVIEW_INTERVAL);
  }
  for (auto& outcome : outcomes) {
    if (reviewDate > TimestampSecs::max() - outcome.interval) {
      throw std::overflow_error{"Scheduled due date exceeds the timestamp range"};
    }
    outcome.dueDate = reviewDate + outcome.interval;
  }
  return outcomes;
}

}
