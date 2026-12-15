#include <gtest/gtest.h>
#include <ctime>
#include <zikron/review/ReviewService.hpp>
#include <zikron/review/ReviewSettings.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>
#include <zikron/persistence/DeckRepository.hpp>

namespace {

using namespace zikron;
using namespace zikron::review;
using namespace std::chrono;

class ReviewServiceTest : public ::testing::Test {
protected:
  void SetUp() override {
    path = std::filesystem::temp_directory_path() / ("zikron-review-" + Uuid::generateV4().toString() + ".sqlite3");
    reopen();
    ASSERT_TRUE(repository->saveCard(card));
  }

  void reopen() {
    service.reset();
    historyRepository.reset();
    cardService.reset();
    deckService.reset();
    deckRepository.reset();
    templates.reset();
    repository.reset();
    database.reset();
    database = std::make_unique<persistence::SqliteDatabase>(path);
    repository = std::make_unique<persistence::CardRepository>(*database);
    templates = std::make_unique<persistence::TemplateRepository>(*database);
    cardService = std::make_unique<cards::CardService>(*repository, *templates);
    historyRepository = std::make_unique<persistence::ReviewHistoryRepository>(*database);
    deckRepository = std::make_unique<persistence::DeckRepository>(*database);
    deckService = std::make_unique<decks::DeckService>(*deckRepository);
    service = std::make_unique<ReviewService>(*cardService, *deckService, *historyRepository, *database);
  }

  void TearDown() override {
    service.reset();
    historyRepository.reset();
    cardService.reset();
    deckService.reset();
    deckRepository.reset();
    templates.reset();
    repository.reset();
    database.reset();
    std::error_code error;
    std::filesystem::remove(path, error);
  }

  void downgradeOptionsSchema() {
    database->prepare("ALTER TABLE review_history DROP COLUMN completed_phase").execute();
    database->prepare("ALTER TABLE cards DROP COLUMN learning_step").execute();
    database->prepare("DROP INDEX decks_options_group").execute();
    database->prepare("ALTER TABLE decks DROP COLUMN deck_options_group_id").execute();
    database->prepare("DROP TABLE deck_options_groups").execute();
    database->prepare("DROP INDEX review_history_review_date").execute();
    database->prepare("ALTER TABLE review_history DROP COLUMN previous_phase").execute();
  }

  TimestampSecs nextMidnight(TimestampSecs time) const {
    const auto timestamp = system_clock::to_time_t(time);
    std::tm local{};
    if (!localtime_r(&timestamp, &local)) throw std::runtime_error{"Invalid test day"};
    ++local.tm_mday;
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    local.tm_isdst = -1;
    return floor<seconds>(system_clock::from_time_t(std::mktime(&local)));
  }

  Uuid scheduledCard(ReviewPhase phase, TimestampSecs dueDate, TimestampSecs lastReviewDate) {
    cards::Card scheduled{1, 1};
    scheduled.setReviewPhase(phase);
    scheduled.setMemoryState(MemoryState{1.0, 0.1, 5.0});
    scheduled.setLastReviewDate(lastReviewDate);
    scheduled.setDueDate(dueDate);
    if (!repository->saveCard(scheduled)) throw std::runtime_error{repository->getLastError()};
    return scheduled.getId();
  }

  std::int64_t historyCount() {
    auto statement = database->prepare("SELECT count(*) FROM review_history");
    if (!statement.step()) throw std::runtime_error{"History count query returned no row"};
    return statement.columnInt64(0);
  }

  std::filesystem::path path;
  std::unique_ptr<persistence::SqliteDatabase> database;
  std::unique_ptr<persistence::CardRepository> repository;
  std::unique_ptr<persistence::TemplateRepository> templates;
  std::unique_ptr<cards::CardService> cardService;
  std::unique_ptr<persistence::DeckRepository> deckRepository;
  std::unique_ptr<decks::DeckService> deckService;
  std::unique_ptr<persistence::ReviewHistoryRepository> historyRepository;
  std::unique_ptr<ReviewService> service;
  cards::Card card{1, 1};
  Fsrs7 referenceModel;
  TimestampSecs now{seconds{1800000000}};
};

TEST_F(ReviewServiceTest, DailyProgressCountsOnlyGraduationsAndRetainsLearningInTargets) {
  deckService->editDeckOptions(1, 2, 3);
  auto other = cardService->createCard(1, 1, {}, {});
  const auto due = scheduledCard(ReviewPhase::Review, now, now - hours{48});
  const auto check = [&](TimestampSecs at, int newCompleted, int newTotal, int dueCompleted, int dueTotal, int learning) {
    const auto counts = service->getDeckReviewCounts(at, 1).at(1);
    EXPECT_EQ(counts.newCompleted, newCompleted);
    EXPECT_EQ(counts.newTotal, newTotal);
    EXPECT_EQ(counts.dueCompleted, dueCompleted);
    EXPECT_EQ(counts.dueTotal, dueTotal);
    EXPECT_EQ(counts.learning, learning);
  };
  check(now, 0, 2, 0, 1, 0);
  const auto fail = service->submitReview(due, now, Grade::Again);
  EXPECT_FALSE(fail.completedPhase);
  check(now, 0, 2, 0, 1, 1);
  const auto first = service->submitReview(card.getId(), now + seconds{1}, Grade::Good);
  EXPECT_FALSE(first.completedPhase);
  check(now + seconds{1}, 0, 2, 0, 1, 2);
  const auto second = service->submitReview(card.getId(), now + seconds{2}, Grade::Good);
  EXPECT_EQ(second.completedPhase, ReviewPhase::New);
  check(now + seconds{2}, 1, 2, 0, 1, 1);
  const auto firstRecovery = service->submitReview(due, now + seconds{3}, Grade::Good);
  EXPECT_FALSE(firstRecovery.completedPhase);
  check(now + seconds{3}, 1, 2, 0, 1, 1);
  const auto finalRecovery = service->submitReview(due, now + seconds{4}, Grade::Good);
  EXPECT_EQ(finalRecovery.completedPhase, ReviewPhase::Review);
  check(now + seconds{4}, 1, 2, 1, 1, 0);
  const auto direct = service->submitReview(other.getId(), now + seconds{5}, Grade::Easy);
  EXPECT_EQ(direct.completedPhase, ReviewPhase::New);
  check(now + seconds{5}, 2, 2, 1, 1, 0);
  EXPECT_FALSE(service->getNextCard(1, now + seconds{5}));
  const auto used = historyRepository->countDailyUsage(now - hours{1}, now + hours{1}).at(1);
  EXPECT_EQ(used.newCards, 2);
  EXPECT_EQ(used.reviews, 3);
  EXPECT_EQ(historyCount(), 6);
  reopen();
  check(now + seconds{5}, 2, 2, 1, 1, 0);
}

TEST_F(ReviewServiceTest, CarriedOverNewLearningCompletesDueWorkWithoutUsingTodaysBudget) {
  const auto midnight = nextMidnight(now);
  const auto first = service->submitReview(card.getId(), midnight - minutes{5}, Grade::Good);
  EXPECT_FALSE(first.completedPhase);
  ASSERT_GT(first.dueDate, midnight);
  auto other = cardService->createCard(1, 1, {}, {});
  deckService->editDeckOptions(1, 1, 1);
  auto counts = service->getDeckReviewCounts(midnight, 1).at(1);
  EXPECT_EQ(counts.newTotal, 1);
  EXPECT_EQ(counts.newCompleted, 0);
  EXPECT_EQ(counts.dueTotal, 1);
  EXPECT_EQ(counts.dueCompleted, 0);
  EXPECT_EQ(counts.learning, 1);
  // A repetition after midnight must not relabel an earlier introduction as New.
  EXPECT_FALSE(service->submitReview(card.getId(), midnight, Grade::Hard).completedPhase);
  const auto completed = service->submitReview(card.getId(), midnight + minutes{10}, Grade::Good);
  EXPECT_EQ(completed.completedPhase, ReviewPhase::Review);
  counts = service->getDeckReviewCounts(midnight + minutes{10}, 1).at(1);
  EXPECT_EQ(counts.newTotal, 1);
  EXPECT_EQ(counts.newCompleted, 0);
  EXPECT_EQ(counts.dueTotal, 1);
  EXPECT_EQ(counts.dueCompleted, 1);
  EXPECT_EQ(counts.learning, 0);
  EXPECT_TRUE(historyRepository->countDailyUsage(midnight, nextMidnight(midnight)).empty());
  auto otherDeck = deckService->createDeck("Other");
  auto extra = cardService->createCard(otherDeck.getId(), 1, {}, {});
  service->submitReview(extra.getId(), midnight, Grade::Easy);
  EXPECT_EQ(service->getDeckReviewCounts(midnight, otherDeck.getId()).at(otherDeck.getId()).newCompleted, 1);
  EXPECT_EQ(service->getDeckReviewCounts(midnight, 1).size(), 1);
  EXPECT_EQ(service->getDeckReviewCounts(midnight, 1).at(1).newCompleted, 0);
  EXPECT_THROW(service->getDeckReviewCounts(midnight, -1), std::invalid_argument);
  EXPECT_THROW(service->getDeckReviewCounts(midnight, 999), std::out_of_range);
}

TEST_F(ReviewServiceTest, UpgradeNineReconstructsOnlyKnownLatestCompletions) {
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  EXPECT_FALSE(first.completedPhase);
  const auto done = service->submitReview(card.getId(), now + seconds{1}, Grade::Good);
  auto unknown = cardService->createCard(1, 1, {}, {});
  service->submitReview(unknown.getId(), now + seconds{2}, Grade::Easy);
  const auto due = scheduledCard(ReviewPhase::Review, now, now - hours{48});
  service->submitReview(due, now + seconds{3}, Grade::Good);
  auto pending = cardService->createCard(1, 1, {}, {});
  service->submitReview(pending.getId(), now + seconds{4}, Grade::Good);
  auto hidePhase = database->prepare("UPDATE review_history SET previous_phase=NULL WHERE card_id=?1");
  hidePhase.bindText(1, unknown.getId().toString());
  hidePhase.execute();
  database->prepare("ALTER TABLE review_history DROP COLUMN completed_phase").execute();
  database->prepare("PRAGMA user_version=9").execute();
  reopen();
  const auto counts = service->getDeckReviewCounts(now + seconds{5}).at(1);
  EXPECT_EQ(counts.newCompleted, 1);
  EXPECT_EQ(counts.newTotal, 2);
  EXPECT_EQ(counts.dueCompleted, 1);
  EXPECT_EQ(counts.dueTotal, 1);
  EXPECT_EQ(counts.learning, 1);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), done.dueDate);
  EXPECT_EQ(historyCount(), 5);
  auto unknownHistory = database->prepare("SELECT completed_phase FROM review_history WHERE card_id=?1");
  unknownHistory.bindText(1, unknown.getId().toString());
  ASSERT_TRUE(unknownHistory.step());
  EXPECT_TRUE(unknownHistory.isNull(0));
  auto check = database->prepare("PRAGMA foreign_key_check");
  EXPECT_FALSE(check.step());
}

TEST_F(ReviewServiceTest, FailedGraduationDoesNotRecordProgress) {
  service->submitReview(card.getId(), now, Grade::Good);
  database->prepare("CREATE TRIGGER reject_completion BEFORE INSERT ON review_history BEGIN SELECT RAISE(ABORT, 'reject'); END").execute();
  EXPECT_THROW(service->submitReview(card.getId(), now + seconds{1}, Grade::Good), persistence::SqliteError);
  const auto counts = service->getDeckReviewCounts(now + seconds{1}).at(1);
  EXPECT_EQ(counts.newCompleted, 0);
  EXPECT_EQ(counts.newTotal, 1);
  EXPECT_EQ(counts.learning, 1);
  EXPECT_EQ(historyCount(), 1);
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Learning);
}

TEST_F(ReviewServiceTest, EveryGradeAppliesLearningStepsAndRollsBackOnFailure) {
  const std::array startStates{
    std::pair{ReviewPhase::New, 0}, std::pair{ReviewPhase::Learning, 0},
    std::pair{ReviewPhase::Learning, 1}, std::pair{ReviewPhase::Review, 0}
  };
  for (const auto& [phase, step] : startStates) {
    for (const auto grade : {Grade::Again, Grade::Hard, Grade::Good, Grade::Easy}) {
      card.setReviewPhase(phase);
      if (phase == ReviewPhase::Learning) card.setLearningStep(step);
      ASSERT_TRUE(repository->saveCard(card));
      const auto preview = service->calculateIntervals(card.getId(), now).at(static_cast<std::size_t>(grade) - 1);
      const auto original = repository->findCardById(card.getId());
      ASSERT_TRUE(original);
      EXPECT_EQ(original->getReviewPhase(), phase);
      EXPECT_EQ(original->getLearningStep(), card.getLearningStep());

      const auto result = service->submitReview(card.getId(), now, grade);
      const auto stored = repository->findCardById(card.getId());
      ASSERT_TRUE(stored);
      EXPECT_EQ(result.interval, preview.interval);
      EXPECT_EQ(result.dueDate, preview.dueDate);
      EXPECT_EQ(result.nextPhase, preview.nextPhase);
      EXPECT_EQ(result.learningStep, preview.learningStep);
      EXPECT_EQ(stored->getDueDate(), result.dueDate);
      EXPECT_EQ(stored->getReviewPhase(), result.nextPhase);
      EXPECT_EQ(stored->getLearningStep(), result.learningStep);

      if (grade == Grade::Again) {
        EXPECT_EQ(result.nextPhase, ReviewPhase::Learning);
        EXPECT_EQ(result.learningStep, 0);
        EXPECT_EQ(result.interval, minutes{1});
      } else if (grade == Grade::Hard && phase != ReviewPhase::Review) {
        EXPECT_EQ(result.nextPhase, ReviewPhase::Learning);
        EXPECT_EQ(result.learningStep, step);
        EXPECT_EQ(result.interval, step == 0 ? seconds{330} : seconds{600});
      } else if (grade == Grade::Good && phase != ReviewPhase::Review && step == 0) {
        EXPECT_EQ(result.nextPhase, ReviewPhase::Learning);
        EXPECT_EQ(result.learningStep, 1);
        EXPECT_EQ(result.interval, minutes{10});
      } else {
        EXPECT_EQ(result.nextPhase, ReviewPhase::Review);
        EXPECT_FALSE(result.learningStep);
        EXPECT_GE(result.interval, hours{24});
      }
    }
  }
  card.setReviewPhase(ReviewPhase::Learning);
  card.setLearningStep(1);
  ASSERT_TRUE(repository->saveCard(card));
  database->prepare(
    "CREATE TRIGGER fail_phase_history BEFORE INSERT ON review_history"
    " BEGIN SELECT RAISE(ABORT, 'history save failed'); END").execute();
  EXPECT_THROW(service->submitReview(card.getId(), now, Grade::Good), persistence::SqliteError);
  reopen();
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Learning);
  EXPECT_EQ(repository->findCardById(card.getId())->getLearningStep(), 1);
  EXPECT_EQ(historyCount(), 16);
}

TEST_F(ReviewServiceTest, ConsecutiveGoodAnswersGraduateEvenWhenLearnAheadIsUsed) {
  deckService->editDeckOptions(1, 1, 1);
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  EXPECT_EQ(first.interval, minutes{10});
  EXPECT_EQ(first.learningStep, 1);
  reopen();
  ASSERT_TRUE(service->getNextCard(1, now + seconds{5}));
  EXPECT_EQ(service->getNextCard(1, now + seconds{5})->getId(), card.getId());
  EXPECT_EQ(repository->findCardById(card.getId())->getLearningStep(), 1);
  const auto secondTime = now + seconds{5};
  const auto choices = service->calculateIntervals(card.getId(), secondTime);
  EXPECT_GE(choices.at(2).interval, hours{24});
  EXPECT_GE(choices.at(3).interval, choices.at(2).interval + hours{24});
  const auto second = service->submitReview(card.getId(), secondTime, Grade::Good);
  EXPECT_EQ(second.interval, choices.at(2).interval);
  EXPECT_EQ(second.nextPhase, ReviewPhase::Review);
  EXPECT_FALSE(second.learningStep);
  EXPECT_FALSE(service->getNextCard(1, secondTime));
  auto usage = historyRepository->countDailyUsage(now - hours{1}, now + hours{1});
  EXPECT_EQ(usage.at(1).newCards, 1);
  EXPECT_EQ(usage.at(1).reviews, 1);
  EXPECT_EQ(historyCount(), 2);
}

TEST_F(ReviewServiceTest, PassingReviewAnswersNeverLoopAtSubdayIntervals) {
  const MemoryState state{0.1, 0.001, 8.0};
  card.setReviewPhase(ReviewPhase::Review);
  card.setMemoryState(state);
  card.setLastReviewDate(now - minutes{5});
  card.setDueDate(now);
  ASSERT_TRUE(repository->saveCard(card));
  const auto raw = referenceModel.calculateOutcome(state, 300.0 / 86400.0, Grade::Good);
  EXPECT_LT(raw.interval, 1.0);
  const auto options = service->calculateIntervals(card.getId(), now);
  EXPECT_EQ(options.at(0).interval, minutes{1});
  EXPECT_GE(options.at(1).interval, hours{24});
  EXPECT_GE(options.at(2).interval, options.at(1).interval + hours{24});
  EXPECT_GE(options.at(3).interval, options.at(2).interval + hours{24});
  const auto result = service->submitReview(card.getId(), now, Grade::Good);
  EXPECT_EQ(result.interval, options.at(2).interval);
  EXPECT_EQ(result.nextPhase, ReviewPhase::Review);
  EXPECT_DOUBLE_EQ(result.memoryState.s_long, raw.memoryState.s_long);
  EXPECT_DOUBLE_EQ(result.memoryState.s_short, raw.memoryState.s_short);
  EXPECT_DOUBLE_EQ(result.memoryState.d, raw.memoryState.d);
  EXPECT_FALSE(service->getNextCard(1, now));
}

TEST_F(ReviewServiceTest, UpgradeEightPreservesExistingSchedulesAndFinishesLearningAtFinalStep) {
  const auto answer = service->submitReview(card.getId(), now, Grade::Again);
  cards::Card newCard{1, 1};
  cards::Card reviewCard{1, 1};
  reviewCard.setReviewPhase(ReviewPhase::Review);
  ASSERT_TRUE(repository->saveCard(newCard));
  ASSERT_TRUE(repository->saveCard(reviewCard));
  database->prepare("ALTER TABLE review_history DROP COLUMN completed_phase").execute();
  database->prepare("ALTER TABLE cards DROP COLUMN learning_step").execute();
  database->prepare("PRAGMA user_version=8").execute();
  reopen();
  const auto restored = repository->findCardById(card.getId());
  ASSERT_TRUE(restored);
  ASSERT_TRUE(restored->getMemoryState());
  EXPECT_EQ(restored->getReviewPhase(), ReviewPhase::Learning);
  EXPECT_EQ(restored->getLearningStep(), 1);
  EXPECT_EQ(restored->getDueDate(), answer.dueDate);
  EXPECT_EQ(restored->getLastReviewDate(), now);
  EXPECT_DOUBLE_EQ(restored->getMemoryState()->s_long, answer.memoryState.s_long);
  EXPECT_DOUBLE_EQ(restored->getMemoryState()->s_short, answer.memoryState.s_short);
  EXPECT_DOUBLE_EQ(restored->getMemoryState()->d, answer.memoryState.d);
  EXPECT_FALSE(repository->findCardById(newCard.getId())->getLearningStep());
  EXPECT_FALSE(repository->findCardById(reviewCard.getId())->getLearningStep());
  EXPECT_EQ(historyCount(), 1);
  EXPECT_EQ(service->calculateIntervals(card.getId(), answer.dueDate).at(2).nextPhase, ReviewPhase::Review);
  EXPECT_THROW(database->prepare("UPDATE cards SET learning_step=-1").execute(), persistence::SqliteError);
  auto check = database->prepare("PRAGMA foreign_key_check");
  EXPECT_FALSE(check.step());
}

TEST_F(ReviewServiceTest, UpgradingVersionThreeAssignsPhaseAndPreservesCardsAndHistory) {
  cards::Card unreviewed{1, 1};
  ASSERT_TRUE(repository->saveCard(unreviewed));
  const auto result = service->submitReview(card.getId(), now, Grade::Easy);
  downgradeOptionsSchema();
  database->prepare("ALTER TABLE cards DROP COLUMN review_phase").execute();
  database->prepare("ALTER TABLE decks DROP COLUMN icon").execute();
  database->prepare("ALTER TABLE templates DROP COLUMN front_field_ids").execute();
  database->prepare("PRAGMA user_version = 3").execute();
  reopen();
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Review);
  EXPECT_EQ(repository->findCardById(unreviewed.getId())->getReviewPhase(), ReviewPhase::New);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), result.dueDate);
  EXPECT_EQ(repository->findCardById(card.getId())->getLastReviewDate(), now);
  EXPECT_EQ(historyCount(), 1);
  reopen();
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Review);
}

TEST_F(ReviewServiceTest, UpgradingVersionSixMergesPhasesWithoutChangingHistoryOrSchedule) {
  const auto result = service->submitReview(card.getId(), now, Grade::Again);
  const auto before = repository->findCardById(card.getId());
  ASSERT_TRUE(before);
  cards::Card newCard{1, 1};
  cards::Card learningCard{1, 1};
  learningCard.setReviewPhase(ReviewPhase::Learning);
  cards::Card reviewCard{1, 1};
  reviewCard.setReviewPhase(ReviewPhase::Review);
  ASSERT_TRUE(repository->saveCard(newCard));
  ASSERT_TRUE(repository->saveCard(learningCard));
  ASSERT_TRUE(repository->saveCard(reviewCard));
  downgradeOptionsSchema();
  // Recreate the version-six constraint and restore an old phase-3 card.
  {
    auto transaction = database->beginTransaction();
    database->prepare("ALTER TABLE cards ADD COLUMN old_phase INTEGER NOT NULL DEFAULT 0 CHECK (old_phase IN (0, 1, 2, 3))").execute();
    database->prepare("UPDATE cards SET old_phase=review_phase").execute();
    auto phase = database->prepare("UPDATE cards SET old_phase=3 WHERE id=?1");
    phase.bindText(1, card.getId().toString());
    phase.execute();
    database->prepare("ALTER TABLE cards DROP COLUMN review_phase").execute();
    database->prepare("ALTER TABLE cards RENAME COLUMN old_phase TO review_phase").execute();
    database->prepare("PRAGMA user_version = 6").execute();
    transaction.commit();
  }

  reopen();
  const auto restored = repository->findCardById(card.getId());
  ASSERT_TRUE(restored);
  EXPECT_EQ(restored->getReviewPhase(), ReviewPhase::Learning);
  EXPECT_EQ(restored->getDueDate(), before->getDueDate());
  EXPECT_EQ(restored->getLastReviewDate(), before->getLastReviewDate());
  EXPECT_EQ(restored->getDateModified(), before->getDateModified());
  ASSERT_TRUE(restored->getMemoryState());
  EXPECT_DOUBLE_EQ(restored->getMemoryState()->s_long, result.memoryState.s_long);
  EXPECT_DOUBLE_EQ(restored->getMemoryState()->s_short, result.memoryState.s_short);
  EXPECT_DOUBLE_EQ(restored->getMemoryState()->d, result.memoryState.d);
  EXPECT_EQ(repository->findCardById(newCard.getId())->getReviewPhase(), ReviewPhase::New);
  EXPECT_EQ(repository->findCardById(learningCard.getId())->getReviewPhase(), ReviewPhase::Learning);
  EXPECT_EQ(repository->findCardById(reviewCard.getId())->getReviewPhase(), ReviewPhase::Review);
  EXPECT_EQ(historyCount(), 1);
  EXPECT_THROW(database->prepare("UPDATE cards SET review_phase=3").execute(), persistence::SqliteError);
  {
    auto check = database->prepare("PRAGMA foreign_key_check");
    EXPECT_FALSE(check.step());
  }
  reopen();
  EXPECT_EQ(historyCount(), 1);
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Learning);
}

TEST_F(ReviewServiceTest, SharedDailyBudgetReservesReviewsAndAllowsLearning) {
  deckService->editDeckOptions(1, 2, 2);
  auto due = cardService->createCard(1, 1, {}, {});
  due.setReviewPhase(ReviewPhase::Review);
  due.setDueDate(now + seconds{1});
  ASSERT_TRUE(repository->saveCard(due));
  auto extra = cardService->createCard(1, 1, {}, {});
  auto counts = service->getDeckReviewCounts(now).at(1);
  EXPECT_EQ(counts.newCards, 1);
  EXPECT_EQ(counts.due, 1);
  ASSERT_TRUE(service->getNextCard(1, now));
  ASSERT_EQ(service->getNextCard(1, now)->getId(), due.getId());
  const auto outcome = service->submitReview(due.getId(), now, Grade::Again);
  EXPECT_EQ(service->getDeckReviewCounts(now).at(1).due, 0);
  ASSERT_TRUE(service->getNextCard(1, now));
  const auto first = *service->getNextCard(1, now);
  ASSERT_EQ(first.getReviewPhase(), ReviewPhase::New);
  service->submitReview(first.getId(), now, Grade::Good);
  EXPECT_EQ(service->getDeckReviewCounts(now).at(1).newCards, 0);
  const auto otherNew = first.getId() == card.getId() ? extra.getId() : card.getId();
  EXPECT_THROW(service->submitReview(otherNew, now + seconds{1}, Grade::Good), ReviewLimitError);
  EXPECT_EQ(historyCount(), 2);
  ASSERT_EQ(service->getNextCard(1, outcome.dueDate)->getId(), due.getId());
  service->submitReview(due.getId(), outcome.dueDate, Grade::Easy);
  EXPECT_EQ(historyCount(), 3);
  const auto dayLater = now + hours{48};
  EXPECT_GE(service->getDeckReviewCounts(dayLater).at(1).newCards, 0);
  deckService->editDeckOptions(1, 2, 200);
  EXPECT_EQ(service->getDeckReviewCounts(dayLater).at(1).newCards, 1);
}

TEST_F(ReviewServiceTest, MovingGraduatedCardTransfersProgressAndPreservesReviewState) {
  const auto destination = deckService->createDeck("Destination").getId();
  deckService->editDeckOptions(1, 1, 200);
  deckService->editDeckOptions(destination, 1, 200);
  const auto next = cardService->createCard(1, 1, {}, {});
  const auto other = cardService->createCard(destination, 1, {}, {});
  const auto waiting = cardService->createCard(destination, 1, {}, {});
  const auto id = card.getId();
  ASSERT_EQ(service->submitReview(id, now, Grade::Easy).completedPhase, ReviewPhase::New);
  ASSERT_EQ(service->submitReview(other.getId(), now, Grade::Easy).completedPhase, ReviewPhase::New);
  const auto before = cardService->getCardById(id);
  EXPECT_THROW(cardService->moveCard(id, 999), std::out_of_range);
  EXPECT_THROW(cardService->moveCard(Uuid::generateV4(), destination), std::out_of_range);
  EXPECT_THROW(cardService->moveCard(id, 0), std::invalid_argument);
  EXPECT_EQ(cardService->moveCard(id, 1).getDateModified(), before.getDateModified());

  const auto moved = cardService->moveCard(id, destination);
  EXPECT_EQ(moved.getDeckId(), destination);
  EXPECT_EQ(moved.getId(), id);
  EXPECT_EQ(moved.getDateCreated(), before.getDateCreated());
  EXPECT_EQ(moved.getFields(), before.getFields());
  EXPECT_EQ(moved.getTags(), before.getTags());
  EXPECT_EQ(moved.getLastReviewDate(), before.getLastReviewDate());
  EXPECT_EQ(moved.getDueDate(), before.getDueDate());
  EXPECT_EQ(moved.getReviewPhase(), before.getReviewPhase());
  EXPECT_EQ(moved.getLearningStep(), before.getLearningStep());
  ASSERT_TRUE(moved.getMemoryState());
  ASSERT_TRUE(before.getMemoryState());
  EXPECT_EQ(moved.getMemoryState()->s_long, before.getMemoryState()->s_long);
  EXPECT_EQ(moved.getMemoryState()->s_short, before.getMemoryState()->s_short);
  EXPECT_EQ(moved.getMemoryState()->d, before.getMemoryState()->d);

  EXPECT_THROW(service->submitReview(id, now + seconds{1}, Grade::Good, ReviewPrecondition{before.getLastReviewDate()}, 1),
               StaleReviewError);
  EXPECT_EQ(historyCount(), 2);
  reopen();
  EXPECT_EQ(cardService->getCardById(id).getDeckId(), destination);
  EXPECT_EQ(historyCount(), 2);
  const auto counts = service->getDeckReviewCounts(now);
  EXPECT_EQ(counts.at(1).newCompleted, 0);
  EXPECT_EQ(counts.at(1).newTotal, 1);
  EXPECT_EQ(counts.at(destination).newCompleted, 2);
  EXPECT_EQ(counts.at(destination).newTotal, 2);
  const auto nextSource = service->getNextCard(1, now);
  ASSERT_TRUE(nextSource);
  EXPECT_EQ(nextSource->getId(), next.getId());
  EXPECT_FALSE(service->getNextCard(destination, now));
  EXPECT_THROW(service->submitReview(waiting.getId(), now, Grade::Easy), ReviewLimitError);
}

TEST_F(ReviewServiceTest, NewLimitResetsAtMidnightAndIsIndependentPerDeck) {
  deckService->editDeckOptions(1, 1, 200);
  auto extra = cardService->createCard(1, 1, {}, {});
  auto otherDeck = deckService->createDeck("Other");
  deckService->editDeckOptions(otherDeck.getId(), 1, 1);
  auto other = cardService->createCard(otherDeck.getId(), 1, {}, {});
  service->submitReview(card.getId(), now, Grade::Good);
  EXPECT_THROW(service->submitReview(extra.getId(), now, Grade::Good), ReviewLimitError);
  ASSERT_TRUE(service->getNextCard(otherDeck.getId(), now));
  service->submitReview(other.getId(), now, Grade::Good);
  EXPECT_EQ(service->getDeckReviewCounts(now).at(otherDeck.getId()).newCards, 0);
  const auto timestamp = system_clock::to_time_t(now);
  std::tm midnight{};
  ASSERT_NE(localtime_r(&timestamp, &midnight), nullptr);
  ++midnight.tm_mday;
  midnight.tm_hour = midnight.tm_min = midnight.tm_sec = 0;
  midnight.tm_isdst = -1;
  auto nextDay = floor<seconds>(system_clock::from_time_t(std::mktime(&midnight)));
  EXPECT_EQ(service->getDeckReviewCounts(nextDay - seconds{1}).at(1).newCards, 0);
  EXPECT_EQ(service->getDeckReviewCounts(nextDay).at(1).newCards, 1);
  reopen();
  EXPECT_EQ(service->getDeckReviewCounts(now).at(1).newCards, 0);
  EXPECT_EQ(service->getDeckReviewCounts(nextDay).at(1).newCards, 1);
}

TEST_F(ReviewServiceTest, ZeroLimitsStillAllowDueLearningAndFailedHistoryDoesNotConsumeBudget) {
  deckService->editDeckOptions(1, 1, 1);
  database->prepare("CREATE TRIGGER fail_budget_history BEFORE INSERT ON review_history BEGIN SELECT RAISE(ABORT, 'failed'); END").execute();
  EXPECT_THROW(service->submitReview(card.getId(), now, Grade::Good), persistence::SqliteError);
  EXPECT_EQ(service->getDeckReviewCounts(now).at(1).newCards, 1);
  EXPECT_EQ(historyCount(), 0);
  database->prepare("DROP TRIGGER fail_budget_history").execute();
  const auto learned = service->submitReview(card.getId(), now, Grade::Again);
  deckService->editDeckOptions(1, 0, 0);
  auto extra = cardService->createCard(1, 1, {}, {});
  EXPECT_THROW(service->submitReview(extra.getId(), now, Grade::Good), ReviewLimitError);
  ASSERT_TRUE(service->getNextCard(1, learned.dueDate));
  EXPECT_EQ(service->getNextCard(1, learned.dueDate)->getId(), card.getId());
  service->submitReview(card.getId(), learned.dueDate, Grade::Easy);
  EXPECT_EQ(historyCount(), 2);
}

TEST_F(ReviewServiceTest, UpgradeSevenPreservesHistoryAndCreatesIndependentOptions) {
  const auto other = deckService->createDeck("Other");
  const auto answer = service->submitReview(card.getId(), now, Grade::Good);
  downgradeOptionsSchema();
  database->prepare("PRAGMA user_version=7").execute();
  reopen();
  const auto firstOptions = deckService->getDeckOptions(1);
  const auto otherOptions = deckService->getDeckOptions(other.getId());
  EXPECT_NE(firstOptions.id, otherOptions.id);
  EXPECT_EQ(firstOptions.newCardsPerDay, 20);
  EXPECT_EQ(otherOptions.maximumReviewsPerDay, 200);
  EXPECT_EQ(historyCount(), 1);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), answer.dueDate);
  auto history = database->prepare("SELECT previous_phase FROM review_history");
  ASSERT_TRUE(history.step());
  EXPECT_TRUE(history.isNull(0));
  EXPECT_TRUE(historyRepository->countDailyUsage(now - hours{1}, now + hours{1}).empty());
  auto check = database->prepare("PRAGMA foreign_key_check");
  EXPECT_FALSE(check.step());
}

TEST_F(ReviewServiceTest, DeckCountsIncludeLaterTodayAndExcludeTheNextDay) {
  persistence::DeckRepository decks{*database};
  decks::Deck otherDeck{"Other"};
  decks::Deck emptyDeck{"Empty"};
  ASSERT_TRUE(decks.saveDeck(otherDeck));
  ASSERT_TRUE(decks.saveDeck(emptyDeck));
  const auto add = [&](std::int64_t deckId, ReviewPhase phase, std::optional<TimestampSecs> due) {
    cards::Card added{deckId, 1};
    added.setReviewPhase(phase);
    if (due) added.setDueDate(*due);
    if (!repository->saveCard(added)) throw std::runtime_error{repository->getLastError()};
  };
  const auto timestamp = system_clock::to_time_t(now);
  std::tm localDate{};
  ASSERT_NE(localtime_r(&timestamp, &localDate), nullptr);
  ++localDate.tm_mday;
  localDate.tm_hour = localDate.tm_min = localDate.tm_sec = 0;
  localDate.tm_isdst = -1;
  const auto nextDay = floor<seconds>(system_clock::from_time_t(std::mktime(&localDate)));
  add(1, ReviewPhase::Review, nextDay);
  add(1, ReviewPhase::Learning, nextDay);
  add(1, ReviewPhase::Review, nextDay - seconds{1});
  add(1, ReviewPhase::Learning, now);
  add(1, ReviewPhase::Learning, now - hours{1});
  add(1, ReviewPhase::Learning, now + seconds{1});
  add(1, ReviewPhase::Review, now - hours{2});
  add(1, ReviewPhase::Review, now + seconds{1});
  add(otherDeck.getId(), ReviewPhase::New, {});
  const auto counts = service->getDeckReviewCounts(now);
  ASSERT_EQ(counts.size(), 3);
  EXPECT_EQ(counts.at(1).newCards, 1);
  EXPECT_EQ(counts.at(1).learning, 3);
  EXPECT_EQ(counts.at(1).due, 3);
  EXPECT_EQ(counts.at(otherDeck.getId()).newCards, 1);
  EXPECT_EQ(counts.at(otherDeck.getId()).learning, 0);
  EXPECT_EQ(counts.at(emptyDeck.getId()).newCards, 0);
  EXPECT_EQ(counts.at(emptyDeck.getId()).learning, 0);
  EXPECT_EQ(counts.at(emptyDeck.getId()).due, 0);
  EXPECT_EQ(historyCount(), 0);
  service->submitReview(card.getId(), now, Grade::Easy);
  const auto updated = service->getDeckReviewCounts(now);
  EXPECT_EQ(updated.at(1).newCards, 0);
  EXPECT_EQ(updated.at(1).due, 3);
  const auto later = service->getDeckReviewCounts(now + seconds{1});
  EXPECT_EQ(later.at(1).learning, 3);
  EXPECT_EQ(later.at(1).due, 3);
  cardService->deleteCard(card.getId());
  EXPECT_EQ(service->getDeckReviewCounts(now).at(1).newCards, 0);
}

TEST_F(ReviewServiceTest, AgainThenShortHardKeepsTheCardInLearningCounts) {
  card.setReviewPhase(ReviewPhase::Review);
  card.setMemoryState(MemoryState{0.1, 0.001, 8.0});
  card.setLastReviewDate(now - hours{24});
  card.setDueDate(now);
  ASSERT_TRUE(repository->saveCard(card));
  const auto before = service->getDeckReviewCounts(now).at(1);
  EXPECT_EQ(before.due, 1);
  const auto failed = service->submitReview(card.getId(), now, Grade::Again);
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Learning);
  const auto afterAgain = service->getDeckReviewCounts(now).at(1);
  EXPECT_EQ(afterAgain.learning, 1);
  EXPECT_EQ(afterAgain.due, 0);
  const auto hard = service->submitReview(card.getId(), failed.dueDate, Grade::Hard);
  ASSERT_LT(hard.interval, hours{24});
  EXPECT_GT(hard.dueDate, hard.reviewDate);
  reopen();
  EXPECT_EQ(repository->findCardById(card.getId())->getReviewPhase(), ReviewPhase::Learning);
  const auto afterHard = service->getDeckReviewCounts(hard.reviewDate).at(1);
  EXPECT_EQ(afterHard.learning, 1);
  EXPECT_EQ(afterHard.due, 0);
  const auto early = service->getNextCard(1, hard.reviewDate);
  EXPECT_EQ(early.has_value(), hard.interval <= minutes{20} && hard.dueDate < nextMidnight(hard.reviewDate));
  if (early) EXPECT_EQ(early->getId(), card.getId());
  ASSERT_TRUE(service->getNextCard(1, hard.dueDate));
  EXPECT_EQ(service->getNextCard(1, hard.dueDate)->getId(), card.getId());
  EXPECT_EQ(historyCount(), 2);
}

TEST_F(ReviewServiceTest, SelectsDueThenNewCardsInStableOrder) {
  ASSERT_TRUE(repository->deleteCard(card.getId()));
  persistence::DeckRepository decks{*database};
  decks::Deck otherDeck{"Other deck"};
  ASSERT_TRUE(decks.saveDeck(otherDeck));

  const auto create = [&](const char* id, std::int64_t deckId, TimestampSecs created,
                          std::optional<TimestampSecs> due) {
    cards::Card result{Uuid::fromString(id), deckId, 1, created, created};
    if (due) { result.setDueDate(*due); result.setReviewPhase(ReviewPhase::Review); }
    if (!repository->saveCard(result)) throw std::runtime_error{repository->getLastError()};
    return result.getId();
  };
  const auto olderNew = create("00000000-0000-4000-8000-000000000001", 1, now - hours{2}, {});
  const auto tiedNew = create("00000000-0000-4000-8000-000000000002", 1, now - hours{2}, {});
  const auto newerNew = create("00000000-0000-4000-8000-000000000003", 1, now - hours{1}, {});
  const auto olderDue = create("00000000-0000-4000-8000-000000000004", 1, now, now - hours{2});
  const auto tiedDue = create("00000000-0000-4000-8000-000000000005", 1, now, now - hours{2});
  const auto dueNow = create("00000000-0000-4000-8000-000000000006", 1, now, now);
  const auto laterToday = create("00000000-0000-4000-8000-000000000007", 1, now, now + seconds{1});
  const auto tomorrow = create("00000000-0000-4000-8000-000000000009", 1, now, nextMidnight(now));
  const auto otherDue = create("00000000-0000-4000-8000-000000000008", otherDeck.getId(), now, now - hours{3});

  ASSERT_TRUE(service->getNextCard(otherDeck.getId(), now));
  EXPECT_EQ(service->getNextCard(otherDeck.getId(), now)->getId(), otherDue);
  for (const auto& expected : {olderDue, tiedDue, dueNow, laterToday, olderNew, tiedNew, newerNew}) {
    const auto next = service->getNextCard(1, now);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->getId(), expected);
    EXPECT_EQ(service->getNextCard(1, now)->getId(), expected);
    const auto outcome = service->submitReview(expected, now, Grade::Easy);
    EXPECT_GT(outcome.dueDate, now + seconds{1});
  }
  EXPECT_FALSE(service->getNextCard(1, now));
  EXPECT_FALSE(service->getNextCard(1, nextMidnight(now) - seconds{1}));
  ASSERT_TRUE(service->getNextCard(1, nextMidnight(now)));
  EXPECT_EQ(service->getNextCard(1, nextMidnight(now))->getId(), tomorrow);
  EXPECT_EQ(historyCount(), 7);
  EXPECT_THROW(service->getNextCard(0, now), std::invalid_argument);
}

TEST_F(ReviewServiceTest, CalendarDayEligibilityIncludesPreviouslyScheduledLearningAndReview) {
  ASSERT_TRUE(repository->deleteCard(card.getId()));
  const auto dayEnd = nextMidnight(now);
  const auto review = scheduledCard(ReviewPhase::Review, dayEnd - seconds{1}, now - hours{48});
  const auto learning = scheduledCard(ReviewPhase::Learning, dayEnd - seconds{2}, now - hours{48});
  const auto counts = service->getDeckReviewCounts(now).at(1);
  EXPECT_EQ(counts.due, 1);
  EXPECT_EQ(counts.learning, 1);
  ASSERT_TRUE(service->getNextCard(1, now));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), learning);
  ASSERT_TRUE(repository->deleteCard(learning));
  ASSERT_TRUE(service->getNextCard(1, now));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), review);
  EXPECT_EQ(repository->findCardById(review)->getDueDate(), dayEnd - seconds{1});
}

TEST_F(ReviewServiceTest, IntradayRepetitionsWaitWhileOtherCardsRemainAndTakePriorityWhenDue) {
  const auto repetition = scheduledCard(ReviewPhase::Learning, now + minutes{15}, now);
  const auto review = scheduledCard(ReviewPhase::Review, now - hours{1}, now - hours{48});
  ASSERT_TRUE(service->getNextCard(1, now));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), review);
  EXPECT_EQ(service->getNextCard(1, now + minutes{15} - seconds{1})->getId(), review);
  EXPECT_EQ(service->getNextCard(1, now + minutes{15})->getId(), repetition);
  ASSERT_TRUE(repository->deleteCard(review));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), card.getId());
  EXPECT_EQ(service->getNextCard(1, now + minutes{15})->getId(), repetition);
}

TEST_F(ReviewServiceTest, LearnAheadUsesEarliestRepeatOnlyWhenEverythingElseIsExhausted) {
  const auto earlier = scheduledCard(ReviewPhase::Learning, now + minutes{15}, now);
  const auto boundary = scheduledCard(ReviewPhase::Review, now + minutes{20}, now);
  const auto beyond = scheduledCard(ReviewPhase::Learning, now + minutes{20} + seconds{1}, now);
  ASSERT_TRUE(service->getNextCard(1, now));
  // The pending Review repetition reserves one slot, but the New card remains eligible.
  EXPECT_EQ(service->getNextCard(1, now)->getId(), card.getId());
  ASSERT_TRUE(repository->deleteCard(card.getId()));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), earlier);
  ASSERT_TRUE(repository->deleteCard(earlier));
  ASSERT_TRUE(service->getNextCard(1, now));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), boundary);
  ASSERT_TRUE(repository->deleteCard(boundary));
  EXPECT_FALSE(service->getNextCard(1, now));
  ASSERT_TRUE(service->getNextCard(1, now + seconds{1}));
  EXPECT_EQ(service->getNextCard(1, now + seconds{1})->getId(), beyond);
  EXPECT_EQ(repository->findCardById(beyond)->getDueDate(), now + minutes{20} + seconds{1});
  EXPECT_EQ(historyCount(), 0);
}

TEST_F(ReviewServiceTest, LearnAheadNeverPullsTomorrowIntoToday) {
  ASSERT_TRUE(repository->deleteCard(card.getId()));
  const auto midnight = nextMidnight(now);
  const auto beforeMidnight = midnight - minutes{5};
  const auto tomorrow = scheduledCard(ReviewPhase::Learning, midnight + minutes{2}, beforeMidnight);
  EXPECT_FALSE(service->getNextCard(1, beforeMidnight));
  EXPECT_FALSE(service->getNextCard(1, midnight - seconds{1}));
  ASSERT_TRUE(service->getNextCard(1, midnight));
  EXPECT_EQ(service->getNextCard(1, midnight)->getId(), tomorrow);
  EXPECT_EQ(repository->findCardById(tomorrow)->getDueDate(), midnight + minutes{2});
}

TEST_F(ReviewServiceTest, LearnAheadAndCalendarDaySelectionRespectReviewBudget) {
  deckService->editDeckOptions(1, 0, 1);
  const auto reviewed = scheduledCard(ReviewPhase::Review, now, now - hours{48});
  const auto pendingReview = scheduledCard(ReviewPhase::Review, now + minutes{10}, now);
  const auto pendingLearning = scheduledCard(ReviewPhase::Learning, now + minutes{15}, now);
  ASSERT_TRUE(service->getNextCard(1, now));
  ASSERT_EQ(service->getNextCard(1, now)->getId(), reviewed);
  service->submitReview(reviewed, now, Grade::Easy);
  EXPECT_EQ(service->getDeckReviewCounts(now).at(1).due, 0);
  ASSERT_TRUE(service->getNextCard(1, now));
  EXPECT_EQ(service->getNextCard(1, now)->getId(), pendingLearning);
  EXPECT_THROW(service->submitReview(pendingReview, now + minutes{10}, Grade::Good), ReviewLimitError);
  ASSERT_TRUE(repository->deleteCard(pendingLearning));
  EXPECT_FALSE(service->getNextCard(1, now));
  EXPECT_FALSE(service->getNextCard(1, now + minutes{10}));
}

TEST_F(ReviewServiceTest, NextCardQueriesUseTheReviewIndexes) {
  const auto check = [&](const char* sql, const char* indexName) {
    auto statement = database->prepare(sql);
    std::string plan;
    while (statement.step()) plan += statement.columnText(3) + '\n';
    EXPECT_NE(plan.find(indexName), std::string::npos) << plan;
    EXPECT_EQ(plan.find("TEMP B-TREE"), std::string::npos) << plan;
    EXPECT_EQ(plan.find("SCAN cards"), std::string::npos) << plan;
  };
  check("EXPLAIN QUERY PLAN SELECT * FROM cards WHERE deck_id=1 AND due_date<=1800000000"
        " AND last_review_date>=1799990000 AND (review_phase=1 OR (1 AND review_phase=2))"
        " ORDER BY due_date, id LIMIT 1", "cards_deck_due_date");
  check("EXPLAIN QUERY PLAN SELECT * FROM cards WHERE deck_id=1 AND due_date<1800080000"
        " AND (last_review_date IS NULL OR last_review_date<1799990000) AND (review_phase=1 OR (1 AND review_phase=2))"
        " ORDER BY due_date, id LIMIT 1", "cards_deck_due_date");
  check("EXPLAIN QUERY PLAN SELECT * FROM cards WHERE deck_id=1 AND due_date IS NULL"
        " ORDER BY date_created, id LIMIT 1", "cards_deck_new");
}

TEST_F(ReviewServiceTest, RejectsStaleSubmissionsBeforeAnyWrite) {
  const auto first = service->submitReview(card.getId(), now, Grade::Good, ReviewPrecondition{std::nullopt});
  EXPECT_THROW(service->submitReview(card.getId(), now + hours{1}, Grade::Again, ReviewPrecondition{std::nullopt}),
               StaleReviewError);
  EXPECT_THROW(service->submitReview(card.getId(), now, Grade::Again, ReviewPrecondition{now}), StaleReviewError);
  ASSERT_EQ(historyCount(), 1);
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  EXPECT_EQ(stored->getDueDate(), first.dueDate);
  EXPECT_EQ(stored->getLastReviewDate(), now);

  const auto later = now + hours{1};
  const auto second = service->submitReview(card.getId(), later, Grade::Easy, ReviewPrecondition{now});
  EXPECT_THROW(service->submitReview(card.getId(), later + seconds{1}, Grade::Again, ReviewPrecondition{now}),
               StaleReviewError);
  EXPECT_EQ(historyCount(), 2);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), second.dueDate);
}

TEST_F(ReviewServiceTest, BatchReservesDailySlotsAndRetainsEligibleDisplayedCard) {
  const auto due = scheduledCard(ReviewPhase::Review, now, now - hours{25});
  const auto learning = scheduledCard(ReviewPhase::Learning, now, now - minutes{10});
  deckService->editDeckOptions(1, 2, 1);
  auto batch = service->getReviewBatch(1, now, 11);
  ASSERT_EQ(batch.size(), 2);
  EXPECT_EQ(batch[0].getId(), learning);
  EXPECT_EQ(batch[1].getId(), due);

  batch = service->getReviewBatch(1, now, 11, due);
  ASSERT_EQ(batch.size(), 2);
  EXPECT_EQ(batch[0].getId(), due);
  EXPECT_EQ(batch[1].getId(), learning);
  service->submitReview(due, now, Grade::Easy);
  batch = service->getReviewBatch(1, now, 11, learning);
  ASSERT_EQ(batch.size(), 1);
  EXPECT_EQ(batch[0].getId(), learning);
}

TEST_F(ReviewServiceTest, BatchKeepsLearningCardsAfterSpendingTheReviewBudget) {
  deckService->editDeckOptions(1, 0, 1);
  const auto displayed = scheduledCard(ReviewPhase::Review, now, now - hours{25});
  for (int i = 0; i < 12; ++i) {
    scheduledCard(ReviewPhase::Review, now - minutes{30}, now - hours{25});
  }
  const auto learning = scheduledCard(ReviewPhase::Learning, now, now - hours{25});
  const auto batch = service->getReviewBatch(1, now, 11);
  ASSERT_EQ(batch.size(), 2);
  EXPECT_EQ(batch[1].getId(), learning);

  const auto withDisplayed = service->getReviewBatch(1, now, 11, displayed);
  ASSERT_EQ(withDisplayed.size(), 2);
  EXPECT_EQ(withDisplayed[0].getId(), displayed);
  EXPECT_EQ(withDisplayed[1].getId(), learning);
}

TEST_F(ReviewServiceTest, ReplayedReviewConfirmsExactlyOneSaveAcrossReopening) {
  const auto id = Uuid::generateV4();
  const ReviewPrecondition initial{std::nullopt};
  const auto first = service->submitReview(card.getId(), now, Grade::Easy, initial, 1, id);
  EXPECT_FALSE(first.replayed);
  reopen();
  const auto replay = service->submitReview(card.getId(), now + seconds{5}, Grade::Easy, initial, 1, id);
  EXPECT_TRUE(replay.replayed);
  EXPECT_EQ(replay.reviewDate, first.reviewDate);
  EXPECT_EQ(replay.completedPhase, first.completedPhase);
  EXPECT_EQ(historyCount(), 1);
  EXPECT_EQ(cardService->getCardById(card.getId()).getDueDate(), first.dueDate);
  EXPECT_THROW(service->submitReview(card.getId(), now + seconds{5}, Grade::Hard, initial, 1, id),
               StaleReviewError);
  EXPECT_EQ(historyCount(), 1);
}

TEST_F(ReviewServiceTest, KeyedSameSecondRepeatCanBeRetriedOnceTimeAdvances) {
  service->submitReview(card.getId(), now, Grade::Again);
  const auto next = service->getReviewBatch(1, now, 11);
  ASSERT_EQ(next.size(), 1);
  EXPECT_EQ(next.front().getId(), card.getId());
  const auto id = Uuid::generateV4();
  const ReviewPrecondition previous{now};
  EXPECT_THROW(service->submitReview(card.getId(), now, Grade::Good, previous, 1, id), ReviewTooSoonError);
  EXPECT_EQ(historyCount(), 1);
  EXPECT_NO_THROW(service->submitReview(card.getId(), now + seconds{1}, Grade::Good, previous, 1, id));
  EXPECT_EQ(historyCount(), 2);
}

TEST_F(ReviewServiceTest, CalculatesAllAnswersWithoutSaving) {
  const auto options = service->calculateIntervals(card.getId(), now);
  for (std::size_t i{0}; i < options.size(); ++i) {
    const auto grade = static_cast<Grade>(i + 1);
    const auto expected = referenceModel.calculateOutcome(std::nullopt, 0.0, grade);
    const auto& option = options.at(i);
    EXPECT_EQ(option.grade, grade);
    EXPECT_DOUBLE_EQ(option.memoryState.s_long, expected.memoryState.s_long);
    EXPECT_DOUBLE_EQ(option.memoryState.s_short, expected.memoryState.s_short);
    EXPECT_DOUBLE_EQ(option.memoryState.d, expected.memoryState.d);
    EXPECT_EQ(option.reviewDate, now);
    EXPECT_EQ(option.dueDate, now + option.interval);
    if (grade == Grade::Easy) {
      EXPECT_EQ(option.interval, std::max(MIN_REVIEW_INTERVAL,
        ceil<seconds>(duration<double, std::ratio<86400>>{expected.interval})));
    } else {
      constexpr std::array learningIntervals{seconds{60}, seconds{330}, seconds{600}};
      EXPECT_EQ(option.interval, learningIntervals.at(i));
    }
  }
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  EXPECT_FALSE(stored->getMemoryState());
  EXPECT_FALSE(stored->getLastReviewDate());
  EXPECT_FALSE(stored->getDueDate());
  EXPECT_EQ(stored->getDateModified(), card.getDateModified());
  EXPECT_EQ(historyCount(), 0);
}

TEST_F(ReviewServiceTest, SubmissionSurvivesReopeningAndPreservesContent) {
  card.setTags({"tag"});
  ASSERT_TRUE(repository->saveCard(card));
  const auto selected = service->submitReview(card.getId(), now, Grade::Good);
  reopen();
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  ASSERT_TRUE(stored->getMemoryState());
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_long, selected.memoryState.s_long);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_short, selected.memoryState.s_short);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->d, selected.memoryState.d);
  EXPECT_EQ(stored->getLastReviewDate(), now);
  EXPECT_EQ(stored->getDueDate(), selected.dueDate);
  EXPECT_EQ(stored->getDateModified(), card.getDateModified());
  EXPECT_EQ(stored->getDateCreated(), card.getDateCreated());
  EXPECT_EQ(stored->getTags(), card.getTags());
  EXPECT_EQ(repository->findCardsByDeckId(1).at(0).getDueDate(), selected.dueDate);
  EXPECT_TRUE(repository->findCardsByTemplateId(1).at(0).getMemoryState());
  ASSERT_EQ(historyCount(), 1);
  auto entry = database->prepare("SELECT id, card_id, review_date, grade FROM review_history");
  ASSERT_TRUE(entry.step());
  EXPECT_NO_THROW(Uuid::fromString(entry.columnText(0)));
  EXPECT_EQ(entry.columnText(1), card.getId().toString());
  EXPECT_EQ(entry.columnInt64(2), now.time_since_epoch().count());
  EXPECT_EQ(entry.columnInt64(3), static_cast<std::int64_t>(Grade::Good));
}

TEST_F(ReviewServiceTest, ContentEditsPreserveScheduleAndHistory) {
  const auto result = service->submitReview(card.getId(), now, Grade::Good);
  const auto front = templates->findTemplateById(1)->getFieldDefinitions().front().id;
  const auto edited = cardService->updateCardContent(card.getId(), {{front, "<p>Edited</p>"}}, {"edited"});
  EXPECT_EQ(edited.getFields().at(front), "<p>Edited</p>");
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  ASSERT_TRUE(stored->getMemoryState());
  EXPECT_EQ(stored->getLastReviewDate(), now);
  EXPECT_EQ(stored->getDueDate(), result.dueDate);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_long, result.memoryState.s_long);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_short, result.memoryState.s_short);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->d, result.memoryState.d);
  EXPECT_EQ(historyCount(), 1);
}

TEST_F(ReviewServiceTest, EveryAnswerUsesSameSavedStateAndFractionalElapsedDays) {
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  const auto nextTime = now + hours{6};
  const auto options = service->calculateIntervals(card.getId(), nextTime);
  for (std::size_t i{0}; i < options.size(); ++i) {
    const auto expected = referenceModel.calculateOutcome(first.memoryState, 0.25, static_cast<Grade>(i + 1));
    EXPECT_DOUBLE_EQ(options.at(i).memoryState.s_long, expected.memoryState.s_long);
    EXPECT_DOUBLE_EQ(options.at(i).memoryState.s_short, expected.memoryState.s_short);
    EXPECT_DOUBLE_EQ(options.at(i).memoryState.d, expected.memoryState.d);
  }
  EXPECT_EQ(repository->findCardById(card.getId())->getLastReviewDate(), now);
  // Submit at the actual answer time, rather than saving an earlier calculation.
  const auto answerTime = now + hours{24};
  const auto selected = service->submitReview(card.getId(), answerTime, Grade::Again);
  const auto expected = referenceModel.calculateOutcome(first.memoryState, 1.0, Grade::Again);
  EXPECT_DOUBLE_EQ(selected.memoryState.s_long, expected.memoryState.s_long);
  EXPECT_DOUBLE_EQ(selected.memoryState.s_short, expected.memoryState.s_short);
  EXPECT_DOUBLE_EQ(selected.memoryState.d, expected.memoryState.d);
  EXPECT_EQ(repository->findCardById(card.getId())->getLastReviewDate(), answerTime);
}

TEST_F(ReviewServiceTest, UsesDefaultModelAcrossReopening) {
  const auto before = service->calculateIntervals(card.getId(), now);
  reopen();
  const auto after = service->calculateIntervals(card.getId(), now);

  for (std::size_t i{0}; i < after.size(); ++i) {
    const auto& original = before.at(i);
    const auto& restored = after.at(i);
    EXPECT_EQ(restored.grade, original.grade);
    EXPECT_DOUBLE_EQ(restored.memoryState.s_long, original.memoryState.s_long);
    EXPECT_DOUBLE_EQ(restored.memoryState.s_short, original.memoryState.s_short);
    EXPECT_DOUBLE_EQ(restored.memoryState.d, original.memoryState.d);
    EXPECT_EQ(restored.interval, original.interval);
    EXPECT_EQ(restored.dueDate, original.dueDate);
    EXPECT_GE(restored.interval, seconds{1});
  }
}

TEST_F(ReviewServiceTest, InvalidRequestsDoNotChangeTheCard) {
  EXPECT_THROW(service->calculateIntervals(Uuid::generateV4(), now), std::out_of_range);
  EXPECT_THROW(service->submitReview(Uuid::generateV4(), now, Grade::Good), std::out_of_range);
  EXPECT_THROW(service->submitReview(card.getId(), now, static_cast<Grade>(0)), FsrsValidationError);
  EXPECT_THROW(service->submitReview(card.getId(), now, static_cast<Grade>(5)), FsrsValidationError);
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  EXPECT_NO_THROW(service->calculateIntervals(card.getId(), now));
  EXPECT_THROW(service->submitReview(card.getId(), now - seconds{1}, Grade::Good), std::invalid_argument);
  EXPECT_THROW(service->submitReview(card.getId(), TimestampSecs::max(), Grade::Good), std::overflow_error);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), first.dueDate);
  EXPECT_EQ(historyCount(), 1);
}

TEST_F(ReviewServiceTest, RejectsIncompleteReviewState) {
  card.setLastReviewDate(now);
  EXPECT_FALSE(repository->saveCard(card));
  EXPECT_FALSE(repository->findCardById(card.getId())->getLastReviewDate());
  EXPECT_NO_THROW(service->calculateIntervals(card.getId(), now));
}

TEST_F(ReviewServiceTest, FailedSaveRollsBackAndAllowsRetry) {
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  auto trigger = database->prepare(
    "CREATE TRIGGER fail_review BEFORE UPDATE ON cards"
    " BEGIN SELECT RAISE(ABORT, 'review save failed'); END");
  trigger.execute();
  EXPECT_THROW(service->submitReview(card.getId(), now + hours{24}, Grade::Again), std::runtime_error);
  const auto stored = repository->findCardById(card.getId());
  EXPECT_EQ(stored->getLastReviewDate(), now);
  EXPECT_EQ(stored->getDateModified(), card.getDateModified());
  EXPECT_EQ(stored->getDueDate(), first.dueDate);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_long, first.memoryState.s_long);
  EXPECT_EQ(historyCount(), 1);
  auto drop = database->prepare("DROP TRIGGER fail_review");
  drop.execute();
  EXPECT_NO_THROW(service->submitReview(card.getId(), now + hours{24}, Grade::Again));
  EXPECT_EQ(historyCount(), 2);
}

TEST_F(ReviewServiceTest, FailedHistoryInsertRollsBackScheduleAndAllowsRetry) {
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  const auto answerTime = now + hours{24};
  auto trigger = database->prepare(
    "CREATE TRIGGER fail_history BEFORE INSERT ON review_history"
    " WHEN (SELECT last_review_date FROM cards WHERE id=NEW.card_id)=NEW.review_date"
    " BEGIN SELECT RAISE(ABORT, 'history save failed'); END");
  trigger.execute();

  EXPECT_THROW(service->submitReview(card.getId(), answerTime, Grade::Again), persistence::SqliteError);
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  ASSERT_TRUE(stored->getMemoryState());
  EXPECT_EQ(stored->getLastReviewDate(), now);
  EXPECT_EQ(stored->getDueDate(), first.dueDate);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_long, first.memoryState.s_long);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_short, first.memoryState.s_short);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->d, first.memoryState.d);
  EXPECT_EQ(historyCount(), 1);

  database->prepare("DROP TRIGGER fail_history").execute();
  const auto retry = service->submitReview(card.getId(), answerTime, Grade::Again);
  reopen();
  ASSERT_EQ(historyCount(), 2);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), retry.dueDate);
  auto entry = database->prepare("SELECT count(*) FROM review_history WHERE review_date=?1 AND grade=1");
  entry.bindInt64(1, answerTime.time_since_epoch().count());
  ASSERT_TRUE(entry.step());
  EXPECT_EQ(entry.columnInt64(0), 1);
}

TEST_F(ReviewServiceTest, UpgradingVersionOnePreservesCardsAndSchedule) {
  card.setTags({"existing"});
  ASSERT_TRUE(repository->saveCard(card));
  const auto first = service->submitReview(card.getId(), now, Grade::Good);
  const auto type = templates->findTemplateById(1);
  ASSERT_TRUE(type);
  const auto definitions = type->getFieldDefinitions();
  downgradeOptionsSchema();
  database->prepare("DROP TABLE review_history").execute();
  database->prepare("DROP INDEX cards_deck_due_date").execute();
  database->prepare("DROP INDEX cards_deck_new").execute();
  database->prepare("ALTER TABLE cards DROP COLUMN review_phase").execute();
  database->prepare("ALTER TABLE decks DROP COLUMN icon").execute();
  database->prepare("ALTER TABLE templates DROP COLUMN front_field_ids").execute();
  database->prepare("PRAGMA user_version = 1").execute();

  reopen();
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  ASSERT_TRUE(stored->getMemoryState());
  EXPECT_EQ(stored->getTags(), card.getTags());
  EXPECT_EQ(stored->getDueDate(), first.dueDate);
  EXPECT_EQ(stored->getLastReviewDate(), now);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_long, first.memoryState.s_long);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->s_short, first.memoryState.s_short);
  EXPECT_DOUBLE_EQ(stored->getMemoryState()->d, first.memoryState.d);
  EXPECT_EQ(templates->findTemplateById(1)->getFieldDefinitions(), definitions);
  EXPECT_EQ(historyCount(), 0);
  service->submitReview(card.getId(), now + hours{24}, Grade::Easy);
  reopen();
  EXPECT_EQ(historyCount(), 1);
}

TEST_F(ReviewServiceTest, UpgradingVersionTwoPreservesReviewHistory) {
  const auto first = service->submitReview(card.getId(), now, Grade::Easy);
  database->prepare("DROP INDEX cards_deck_due_date").execute();
  database->prepare("DROP INDEX cards_deck_new").execute();
  downgradeOptionsSchema();
  database->prepare("ALTER TABLE cards DROP COLUMN review_phase").execute();
  database->prepare("ALTER TABLE decks DROP COLUMN icon").execute();
  database->prepare("ALTER TABLE templates DROP COLUMN front_field_ids").execute();
  database->prepare("PRAGMA user_version = 2").execute();

  reopen();
  auto version = database->prepare("PRAGMA user_version");
  ASSERT_TRUE(version.step());
  EXPECT_EQ(version.columnInt64(0), 13);
  EXPECT_EQ(historyCount(), 1);
  EXPECT_EQ(repository->findCardById(card.getId())->getDueDate(), first.dueDate);
  EXPECT_FALSE(service->getNextCard(1, now));
}

TEST_F(ReviewServiceTest, CardAndDeckDeletionCascadeToHistory) {
  service->submitReview(card.getId(), now, Grade::Good);
  auto other = cardService->createCard(1, 1, {}, {});
  service->submitReview(other.getId(), now, Grade::Easy);
  ASSERT_EQ(historyCount(), 2);
  cardService->deleteCard(card.getId());
  EXPECT_EQ(historyCount(), 1);
  persistence::DeckRepository decks{*database};
  ASSERT_TRUE(decks.deleteDeck(1));
  EXPECT_EQ(historyCount(), 0);
}

TEST_F(ReviewServiceTest, HistoryRejectsInvalidGradesAndReferences) {
  auto transaction = database->beginTransaction();
  EXPECT_THROW(historyRepository->addEntry(ReviewHistoryEntry{card.getId(), now, static_cast<Grade>(0), ReviewPhase::New}, transaction),
               persistence::SqliteError);
  EXPECT_THROW(historyRepository->addEntry(ReviewHistoryEntry{Uuid::generateV4(), now, Grade::Good, ReviewPhase::New}, transaction),
               persistence::SqliteError);
  EXPECT_EQ(historyCount(), 0);
}

TEST_F(ReviewServiceTest, ReviewStateCanBeClearedBySavingAnUnreviewedCard) {
  service->submitReview(card.getId(), now, Grade::Good);
  ASSERT_TRUE(repository->saveCard(card));
  const auto stored = repository->findCardById(card.getId());
  EXPECT_FALSE(stored->getMemoryState());
  EXPECT_FALSE(stored->getLastReviewDate());
  EXPECT_FALSE(stored->getDueDate());
}

}
