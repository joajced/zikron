#pragma once

#include <zikron/cards/CardService.hpp>
#include <zikron/decks/DeckService.hpp>
#include <zikron/persistence/ReviewHistoryRepository.hpp>
#include <zikron/review/Fsrs7.hpp>

namespace zikron::review {

struct ScheduledReview {
  Grade grade;
  MemoryState memoryState;
  TimestampSecs reviewDate;
  std::chrono::seconds interval;
  TimestampSecs dueDate;
  ReviewPhase nextPhase;
  std::optional<std::int32_t> learningStep;
  std::optional<ReviewPhase> completedPhase;
  bool replayed{false};
};

struct ReviewPrecondition {
  std::optional<TimestampSecs> lastReviewDate;
};

class StaleReviewError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

class ReviewTooSoonError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

class ReviewLimitError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

/**
 * @brief Coordinates review session management and scheduling.
 */
class ReviewService {
public:
  ReviewService(cards::CardService& cardService, decks::DeckService& deckService,
                persistence::ReviewHistoryRepository& historyRepository,
                persistence::SqliteDatabase& database) noexcept;

  std::map<std::int64_t, ReviewCounts> getDeckReviewCounts(TimestampSecs now, std::optional<std::int64_t> deckId = std::nullopt) const;
  std::optional<cards::Card> getNextCard(std::int64_t deckId, TimestampSecs now) const;
  std::vector<cards::Card> getReviewBatch(std::int64_t deckId, TimestampSecs now, std::int64_t limit,
                                          std::optional<Uuid> displayedCard = std::nullopt) const;
  std::array<ScheduledReview, 4> calculateIntervals(const Uuid& cardId, TimestampSecs reviewDate) const;
  ScheduledReview submitReview(const Uuid& cardId, TimestampSecs reviewDate, Grade grade,
                               std::optional<ReviewPrecondition> precondition = std::nullopt,
                               std::optional<std::int64_t> expectedDeckId = std::nullopt,
                               std::optional<Uuid> reviewId = std::nullopt) const;

private:
  std::array<ScheduledReview, 4> calculateOutcomes(const cards::Card& card, TimestampSecs reviewDate) const;

  cards::CardService& cardService_;
  decks::DeckService& deckService_;
  persistence::ReviewHistoryRepository& reviewHistoryRepository_;
  persistence::SqliteDatabase& database_;
  Fsrs7 fsrs7_;

  // TODO: ReviewSession struct OR Make ReviewService once per session and add "session metadata" to its attributes
};

}
