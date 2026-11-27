#include <gtest/gtest.h>
#include <zikron/review/ReviewService.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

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
    cardService.reset();
    cardTypes.reset();
    repository.reset();
    database.reset();
    database = std::make_unique<persistence::SqliteDatabase>(path);
    repository = std::make_unique<persistence::CardRepository>(*database);
    cardTypes = std::make_unique<persistence::CardTypeRepository>(*database);
    cardService = std::make_unique<cards::CardService>(*repository, *cardTypes);
    service = std::make_unique<ReviewService>(*cardService);
  }

  void TearDown() override {
    service.reset();
    cardService.reset();
    cardTypes.reset();
    repository.reset();
    database.reset();
    std::error_code error;
    std::filesystem::remove(path, error);
  }

  std::filesystem::path path;
  std::unique_ptr<persistence::SqliteDatabase> database;
  std::unique_ptr<persistence::CardRepository> repository;
  std::unique_ptr<persistence::CardTypeRepository> cardTypes;
  std::unique_ptr<cards::CardService> cardService;
  std::unique_ptr<ReviewService> service;
  cards::Card card{1, 1};
  Fsrs7 referenceModel;
  TimestampSecs now{seconds{1800000000}};
};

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
    EXPECT_GE(option.interval.count(), expected.interval * 86400.0);
    EXPECT_LT(option.interval.count(), expected.interval * 86400.0 + 1.0);
  }
  const auto stored = repository->findCardById(card.getId());
  ASSERT_TRUE(stored);
  EXPECT_FALSE(stored->getMemoryState());
  EXPECT_FALSE(stored->getLastReviewDate());
  EXPECT_FALSE(stored->getDueDate());
  EXPECT_EQ(stored->getDateModified(), card.getDateModified());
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
  EXPECT_TRUE(repository->findCardsByCardTypeId(1).at(0).getMemoryState());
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
  auto drop = database->prepare("DROP TRIGGER fail_review");
  drop.execute();
  EXPECT_NO_THROW(service->submitReview(card.getId(), now + hours{24}, Grade::Again));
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
