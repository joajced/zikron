#include <gtest/gtest.h>

#include <zikron/cards/Card.hpp>
#include <zikron/cards/Template.hpp>
#include <zikron/cards/TemplateService.hpp>

namespace {

TEST(Card, NewCardHasVersion4Uuid) {
  const zikron::cards::Card card{1, 1};

  // The version and variant positions are part of the UUID wire format.
  const std::regex uuidV4{
    "[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"
  };
  EXPECT_TRUE(std::regex_match(card.getId().toString(), uuidV4));
}

TEST(Card, SeparatelyCreatedCardsHaveDifferentIds) {
  const zikron::cards::Card first{1, 1};
  const zikron::cards::Card second{1, 1};

  // A regression check for constant IDs or accidentally reused generator state,
  // not a statistical test of randomness.
  EXPECT_NE(first.getId(), second.getId());
}

TEST(Card, IdIsPreservedWhenEditedOrCopied) {
  zikron::cards::Card card{1, 1};
  const auto originalId = card.getId();

  card.setDeckId(2);
  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  EXPECT_EQ(card.getId(), originalId);

  const auto copy = card;
  EXPECT_EQ(copy.getId(), originalId);
}

TEST(TemplateService, RenamingFieldPreservesItsUuidAndCardValues) {
  zikron::cards::Template type{"Basic"};
  const auto frontId = zikron::Uuid::generateV4();
  const auto backId = zikron::Uuid::generateV4();
  type.setFieldDefinitions({{frontId, "Front"}, {backId, "Back"}});
  type.setSortFieldId(frontId);
  zikron::cards::Card card{1, 1};
  card.setFields({{frontId, "<b>Bonjour</b>"}, {backId, "Hello"}});

  zikron::cards::TemplateService::renameField(type, frontId, "Question");

  EXPECT_EQ(type.getFieldDefinitions().at(0).name, "Question");
  EXPECT_EQ(type.getFieldDefinitions().at(1).name, "Back");
  EXPECT_EQ(card.getFields().at(frontId), "<b>Bonjour</b>");
  EXPECT_EQ(card.getFields().at(backId), "Hello");

  zikron::cards::Template otherType{"Vocabulary"};
  const auto wordId = zikron::Uuid::generateV4();
  otherType.setFieldDefinitions({{wordId, "Word"}});
  otherType.setSortFieldId(wordId);
  EXPECT_NE(wordId, frontId);
  EXPECT_NE(wordId, backId);
  EXPECT_EQ(otherType.getFieldDefinitions().at(0).name, "Word");
  EXPECT_EQ(type.getFieldDefinitions().at(0).name, "Question");
}

TEST(TemplateService, DuplicateNamesAndUnknownUuidsLeaveDefinitionsUnchanged) {
  zikron::cards::Template type{"Basic"};
  const auto frontId = zikron::Uuid::generateV4();
  const auto backId = zikron::Uuid::generateV4();
  const auto missingId = zikron::Uuid::generateV4();
  type.setFieldDefinitions({{frontId, "Front"}, {backId, "Back"}});
  type.setSortFieldId(frontId);
  const auto original = type.getFieldDefinitions();

  EXPECT_THROW(zikron::cards::TemplateService::renameField(type, frontId, "Back"), std::invalid_argument);
  EXPECT_EQ(type.getFieldDefinitions(), original);
  EXPECT_THROW(zikron::cards::TemplateService::renameField(type, missingId, "Question"), std::out_of_range);
  EXPECT_EQ(type.getFieldDefinitions(), original);

  EXPECT_NO_THROW(zikron::cards::TemplateService::renameField(type, frontId, "Front"));
  EXPECT_EQ(type.getFieldDefinitions(), original);
}

TEST(Uuid, ParsingRoundTripsAndRejectsMalformedText) {
  const auto id = zikron::Uuid::generateV4();
  EXPECT_EQ(zikron::Uuid::fromString(id.toString()), id);
  EXPECT_EQ(zikron::Uuid::fromString("ABCDEF01-2345-4678-9ABC-DEF012345678").toString(),
            "abcdef01-2345-4678-9abc-def012345678");
  for (const auto invalid : {"", "abcdef01-2345-4678-9abc-def01234567",
       "abcdef01_2345-4678-9abc-def012345678", "gbcdef01-2345-4678-9abc-def012345678"}) {
    EXPECT_THROW(zikron::Uuid::fromString(invalid), std::invalid_argument);
  }
}

}
