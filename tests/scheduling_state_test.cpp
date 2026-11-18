#include <gtest/gtest.h>

#include <zikron/cards/Card.hpp>

namespace {

using namespace zikron::scheduling;
using zikron::revlog::RevlogReviewKind;

TEST(SchedulingState, NewCardOwnsNewState) {
  const zikron::cards::Card card{1, 1};
  const auto& state = card.getSchedulingState();

  EXPECT_TRUE(std::holds_alternative<NewState>(state.getState()));
  EXPECT_FALSE(state.getReviewState().has_value());
  EXPECT_FALSE(card.getSchedulingState().getMemoryState().has_value());
  EXPECT_EQ(state.getIntervalKind().asRevlogInterval(), 0);
  EXPECT_EQ(state.getRevlogKind(), RevlogReviewKind::LEARNING);
}

TEST(SchedulingState, VisitAndQueriesFollowTheActiveAlternative) {
  zikron::cards::Card card{1, 1};
  const auto id = card.getId();
  const LearnState learning{
    .remainingSteps_ = 2,
    .scheduledSecs_ = 600,
    .memoryState_ = FsrsMemoryState{1.0f, 5.0f}
  };

  card.setSchedulingState(learning);
  const auto visitedInterval = std::visit([](const auto& state) {
    return state.getIntervalKind().asRevlogInterval();
  }, card.getSchedulingState().getState());
  EXPECT_EQ(visitedInterval, -600);
  EXPECT_FALSE(card.getSchedulingState().getReviewState().has_value());
  EXPECT_EQ(card.getSchedulingState().getRevlogKind(), RevlogReviewKind::LEARNING);
  ASSERT_TRUE(card.getSchedulingState().getMemoryState().has_value());
  EXPECT_FLOAT_EQ(card.getSchedulingState().getMemoryState()->stability_, 1.0f);

  const ReviewState review{
    .scheduledDays_ = 7,
    .elapsedDays_ = 6,
    .memoryState_ = FsrsMemoryState{7.0f, 4.0f}
  };
  card.setSchedulingState(review);
  EXPECT_TRUE(std::holds_alternative<ReviewState>(card.getSchedulingState().getState()));
  EXPECT_EQ(card.getSchedulingState().getIntervalKind().asRevlogInterval(), 7);
  EXPECT_EQ(card.getSchedulingState().getRevlogKind(), RevlogReviewKind::FILTERED);
  ASSERT_TRUE(card.getSchedulingState().getReviewState().has_value());
  EXPECT_EQ(card.getSchedulingState().getReviewState()->scheduledDays_, 7u);
  ASSERT_TRUE(card.getSchedulingState().getMemoryState().has_value());
  EXPECT_FLOAT_EQ(card.getSchedulingState().getMemoryState()->stability_, 7.0f);

  card.setSchedulingState(RelearnState{.learning_ = learning, .review_ = review});
  EXPECT_EQ(card.getSchedulingState().getIntervalKind().asRevlogInterval(), -600);
  EXPECT_EQ(card.getSchedulingState().getRevlogKind(), RevlogReviewKind::RELEARNING);
  ASSERT_TRUE(card.getSchedulingState().getReviewState().has_value());
  EXPECT_EQ(card.getSchedulingState().getReviewState()->scheduledDays_, 7u);
  ASSERT_TRUE(card.getSchedulingState().getMemoryState().has_value());
  EXPECT_FLOAT_EQ(card.getSchedulingState().getMemoryState()->stability_, 1.0f);

  card.setSchedulingState(NewState{.position_ = 42});
  EXPECT_EQ(std::get<NewState>(card.getSchedulingState().getState()).position_, 42u);
  EXPECT_FALSE(card.getSchedulingState().getMemoryState().has_value());
  EXPECT_FALSE(card.getSchedulingState().getReviewState().has_value());
  EXPECT_EQ(card.getId(), id);
}

TEST(SchedulingState, CardOwnsItsStateAndCopiesAreIndependent) {
  zikron::cards::Card card{1, 1};
  ReviewState review{.scheduledDays_ = 7};
  card.setSchedulingState(review);
  review.scheduledDays_ = 30;

  EXPECT_EQ(card.getSchedulingState().getIntervalKind().getValue(), 7u);
  EXPECT_EQ(card.getSchedulingState().getRevlogKind(), RevlogReviewKind::FILTERED);
  auto copy = card;
  copy.setSchedulingState(NewState{});
  EXPECT_TRUE(std::holds_alternative<ReviewState>(card.getSchedulingState().getState()));
  EXPECT_TRUE(std::holds_alternative<NewState>(copy.getSchedulingState().getState()));
}

}
