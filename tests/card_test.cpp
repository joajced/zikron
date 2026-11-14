#include <gtest/gtest.h>

#include <zikron/cards/Card.hpp>

namespace {

TEST(Card, NewCardHasVersion4Uuid) {
  const zikron::cards::Card card{1};

  // The version and variant positions are part of the UUID wire format.
  const std::regex uuidV4{
    "[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"
  };
  EXPECT_TRUE(std::regex_match(card.getId().toString(), uuidV4));
}

TEST(Card, SeparatelyCreatedCardsHaveDifferentIds) {
  const zikron::cards::Card first{1};
  const zikron::cards::Card second{1};

  // A regression check for constant IDs or accidentally reused generator state,
  // not a statistical test of randomness.
  EXPECT_NE(first.getId(), second.getId());
}

TEST(Card, IdIsPreservedWhenEditedOrCopied) {
  zikron::cards::Card card{1};
  const auto originalId = card.getId();

  card.setDeckId(2);
  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  EXPECT_EQ(card.getId(), originalId);

  const auto copy = card;
  EXPECT_EQ(copy.getId(), originalId);
}

}
