#include <gtest/gtest.h>
#include <sqlite3.h>

#include <zikron/cards/CardService.hpp>
#include <zikron/cards/CardTypeService.hpp>
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/CardTypeRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace {

class CardRepositoryTest : public ::testing::Test {
protected:
  void SetUp() override {
    directory_ = std::filesystem::temp_directory_path()
      / ("zikron-repository-" + zikron::Uuid::generateV4().toString());
    path_ = directory_ / "cards.sqlite3";
    reopenDatabase();
    ASSERT_EQ(sqlite3_open(path_.string().c_str(), &inspection_), SQLITE_OK);
  }

  void TearDown() override {
    if (inspection_) sqlite3_close(inspection_);
    repository_.reset();
    database_.reset();
    std::error_code error;
    std::filesystem::remove(path_, error);
    std::filesystem::remove(directory_, error);
  }

  void reopenDatabase() {
    repository_.reset();
    database_.reset();
    database_ = std::make_unique<zikron::persistence::SqliteDatabase>(path_);
    repository_ = std::make_unique<zikron::persistence::CardRepository>(*database_);
  }

  std::string query(const char* sql) {
    sqlite3_stmt* raw{nullptr};
    const auto result = sqlite3_prepare_v2(inspection_, sql, -1, &raw, nullptr);
    const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement{raw, sqlite3_finalize};
    if (result != SQLITE_OK || sqlite3_step(raw) != SQLITE_ROW) {
      throw std::runtime_error{sqlite3_errmsg(inspection_)};
    }
    const auto text = sqlite3_column_text(raw, 0);
    return text ? reinterpret_cast<const char*>(text) : "";
  }

  std::filesystem::path directory_;
  std::filesystem::path path_;
  std::unique_ptr<zikron::persistence::SqliteDatabase> database_;
  std::unique_ptr<zikron::persistence::CardRepository> repository_;
  sqlite3* inspection_{nullptr};
};

TEST_F(CardRepositoryTest, DatabaseCreatesSchemaAndPreservesExistingDeck) {
  EXPECT_TRUE(std::filesystem::exists(path_));
  EXPECT_EQ(query("SELECT count(*) FROM sqlite_master WHERE type='table' AND name IN ('cards','decks')"), "2");
  EXPECT_EQ(query("SELECT name FROM decks WHERE id=1"), "Default");
  ASSERT_EQ(sqlite3_exec(inspection_, "UPDATE decks SET name='Renamed' WHERE id=1",
                        nullptr, nullptr, nullptr), SQLITE_OK);
  reopenDatabase();
  EXPECT_EQ(query("SELECT count(*) FROM decks"), "1");
  EXPECT_EQ(query("SELECT name FROM decks WHERE id=1"), "Renamed");
}

TEST_F(CardRepositoryTest, DatabaseRollsBackIfSchemaSetupFails) {
  repository_.reset();
  database_.reset();
  ASSERT_EQ(sqlite3_exec(inspection_,
    "DROP TABLE cards; DROP TABLE decks; CREATE VIEW cards AS SELECT 1 AS deck_id;",
    nullptr, nullptr, nullptr), SQLITE_OK);

  EXPECT_THROW(zikron::persistence::SqliteDatabase{path_}, std::runtime_error);
  EXPECT_EQ(query("SELECT count(*) FROM sqlite_master WHERE type='table' AND name='decks'"), "0");
}

TEST_F(CardRepositoryTest, SavePersistsIdentityAndUpdatesWithoutDuplicates) {
  zikron::cards::Card card{1, 1};
  ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
  EXPECT_EQ(query("SELECT id FROM cards"), card.getId().toString());
  EXPECT_EQ(query("SELECT date_created FROM cards"),
            std::to_string(card.getDateCreated().time_since_epoch().count()));

  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "1");
  reopenDatabase();
  EXPECT_EQ(query("SELECT id FROM cards"), card.getId().toString());
  EXPECT_EQ(query("SELECT date_modified FROM cards"), "123");
}

TEST_F(CardRepositoryTest, SavesEveryStateAndClearsFieldsAfterTransitions) {
  using namespace zikron::scheduling;
  zikron::cards::Card card{1, 1};

  const LearnState learning{.remainingSteps_=2, .scheduledSecs_=600, .elapsedSecs_=120,
                           .memoryState_=FsrsMemoryState{1.5f, 4.0f}};
  card.setSchedulingState(learning);
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_EQ(query("SELECT state || '|' || remaining_steps || '|' || scheduled_secs || '|' || elapsed_secs FROM cards"),
            "1|2|600|120");
  EXPECT_EQ(query("SELECT learning_stability=1.5 AND learning_difficulty=4 AND review_stability IS NULL FROM cards"), "1");

  const ReviewState review{.scheduledDays_=7, .elapsedDays_=8, .lapses_=3,
                          .memoryState_=FsrsMemoryState{6.5f, 5.0f}};
  card.setSchedulingState(review);
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_EQ(query("SELECT state || '|' || scheduled_days || '|' || elapsed_days || '|' || lapses FROM cards"),
            "2|7|8|3");
  EXPECT_EQ(query("SELECT review_stability=6.5 AND review_difficulty=5 AND scheduled_secs IS NULL AND learning_stability IS NULL FROM cards"), "1");

  card.setSchedulingState(RelearnState{.learning_=learning, .review_=review});
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_EQ(query("SELECT state=3 AND remaining_steps=2 AND scheduled_secs=600 AND elapsed_secs=120 AND scheduled_days=7 AND elapsed_days=8 AND lapses=3 AND learning_stability=1.5 AND learning_difficulty=4 AND review_stability=6.5 AND review_difficulty=5 FROM cards"), "1");

  card.setSchedulingState(NewState{.position_=42});
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_EQ(query("SELECT state=0 AND new_position=42 AND remaining_steps IS NULL AND scheduled_secs IS NULL AND elapsed_secs IS NULL AND scheduled_days IS NULL AND elapsed_days IS NULL AND lapses IS NULL AND learning_stability IS NULL AND learning_difficulty IS NULL AND review_stability IS NULL AND review_difficulty IS NULL FROM cards"), "1");
}

TEST_F(CardRepositoryTest, MissingDeckFailsWithoutChangingSavedCard) {
  zikron::cards::Card card{1, 1};
  ASSERT_TRUE(repository_->saveCard(card));
  card.setDeckId(999);
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_FALSE(repository_->getLastError().empty());
  EXPECT_EQ(query("SELECT deck_id FROM cards"), "1");
  card.setDeckId(1);
  EXPECT_TRUE(repository_->saveCard(card));
  EXPECT_TRUE(repository_->getLastError().empty());
}

TEST_F(CardRepositoryTest, InvalidMemoryStateFailsWithoutWriting) {
  zikron::cards::Card card{1, 1};
  card.setSchedulingState(zikron::scheduling::LearnState{
    .memoryState_=zikron::scheduling::FsrsMemoryState{
      std::numeric_limits<float>::quiet_NaN(), 5.0f}
  });
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_FALSE(repository_->getLastError().empty());
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "0");
}

TEST_F(CardRepositoryTest, DatabaseOpenErrorsAreReported) {
  EXPECT_THROW(zikron::persistence::SqliteDatabase{directory_}, std::runtime_error);
}

TEST_F(CardRepositoryTest, CompleteCardRoundTripsAndReplacesContent) {
  zikron::persistence::CardTypeRepository types{*database_};
  const auto basic = types.findCardTypeById(1);
  ASSERT_TRUE(basic);
  ASSERT_EQ(basic->getFieldDefinitions().size(), 2);
  auto fields = basic->getFieldDefinitions().begin();
  const auto first = fields++->first;
  const auto second = fields->first;
  zikron::cards::Card card{1, 1};
  card.setFields({{first, std::string{"<p>caf\u00e9\0HTML</p>", sizeof("<p>caf\u00e9\0HTML</p>") - 1}}, {second, ""}});
  card.setTags({"language::French", "daily", ""});
  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
  const auto id = card.getId();
  reopenDatabase();
  const auto loaded = repository_->findCardById(id);
  ASSERT_TRUE(loaded);
  EXPECT_EQ(loaded->getId(), id);
  EXPECT_EQ(loaded->getDeckId(), 1);
  EXPECT_EQ(loaded->getCardTypeId(), 1);
  EXPECT_EQ(loaded->getDateCreated(), card.getDateCreated());
  EXPECT_EQ(loaded->getDateModified(), card.getDateModified());
  EXPECT_EQ(loaded->getFields(), card.getFields());
  EXPECT_EQ(loaded->getTags(), card.getTags());

  card.setFields({{second, "Updated"}});
  card.setTags({"weekly"});
  ASSERT_TRUE(repository_->saveCard(card));
  const auto updated = repository_->findCardById(id);
  ASSERT_TRUE(updated);
  EXPECT_EQ(updated->getFields(), card.getFields());
  EXPECT_EQ(updated->getTags(), card.getTags());
  EXPECT_EQ(query("SELECT count(*) FROM card_field_values"), "1");
  EXPECT_EQ(query("SELECT count(*) FROM card_tags"), "1");
  card.setFields({});
  card.setTags({});
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_TRUE(repository_->findCardById(id)->getFields().empty());
  EXPECT_TRUE(repository_->findCardById(id)->getTags().empty());
  EXPECT_FALSE(repository_->findCardById(zikron::Uuid::generateV4()));
}

TEST_F(CardRepositoryTest, ReadsEverySchedulingState) {
  using namespace zikron::scheduling;
  const LearnState learning{.remainingSteps_=2, .scheduledSecs_=600, .elapsedSecs_=120,
                           .memoryState_=FsrsMemoryState{1.5f, 4.0f}};
  const ReviewState review{.scheduledDays_=7, .elapsedDays_=8, .lapses_=3,
                          .memoryState_=FsrsMemoryState{6.5f, 5.0f}};
  const std::array<SchedulingState, 5> states{
    NewState{.position_=42}, learning, review,
    RelearnState{.learning_=learning, .review_=review},
    LearnState{.remainingSteps_=5}};
  zikron::cards::Card card{1, 1};
  const auto checkMemory = [](const auto& expected, const auto& actual) {
    ASSERT_EQ(expected.has_value(), actual.has_value());
    if (expected) {
      EXPECT_EQ(expected->stability_, actual->stability_);
      EXPECT_EQ(expected->difficulty_, actual->difficulty_);
    }
  };
  const auto checkLearning = [&](const LearnState& expected, const LearnState& actual) {
    EXPECT_EQ(actual.remainingSteps_, expected.remainingSteps_);
    EXPECT_EQ(actual.scheduledSecs_, expected.scheduledSecs_);
    EXPECT_EQ(actual.elapsedSecs_, expected.elapsedSecs_);
    checkMemory(expected.memoryState_, actual.memoryState_);
  };
  const auto checkReview = [&](const ReviewState& expected, const ReviewState& actual) {
    EXPECT_EQ(actual.scheduledDays_, expected.scheduledDays_);
    EXPECT_EQ(actual.elapsedDays_, expected.elapsedDays_);
    EXPECT_EQ(actual.lapses_, expected.lapses_);
    checkMemory(expected.memoryState_, actual.memoryState_);
  };
  for (const auto& expected : states) {
    card.setSchedulingState(expected);
    ASSERT_TRUE(repository_->saveCard(card));
    const auto loaded = repository_->findCardById(card.getId());
    ASSERT_TRUE(loaded);
    const auto& actual = loaded->getSchedulingState().getState();
    ASSERT_EQ(actual.index(), expected.getState().index());
    std::visit([&](const auto& state) {
      using State = std::remove_cvref_t<decltype(state)>;
      const auto& restored = std::get<State>(actual);
      if constexpr (std::is_same_v<State, NewState>) {
        EXPECT_EQ(restored.position_, state.position_);
      } else if constexpr (std::is_same_v<State, LearnState>) {
        checkLearning(state, restored);
      } else if constexpr (std::is_same_v<State, ReviewState>) {
        checkReview(state, restored);
      } else {
        checkLearning(state.learning_, restored.learning_);
        checkReview(state.review_, restored.review_);
      }
    }, expected.getState());
  }
}

TEST_F(CardRepositoryTest, CollectionQueriesFilterAndOrderCompleteCards) {
  zikron::persistence::CardTypeRepository types{*database_};
  zikron::cards::CardType otherType{"Vocabulary"};
  const auto fieldId = zikron::Uuid::generateV4();
  otherType.setFieldDefinitions({{fieldId, "Word"}});
  ASSERT_TRUE(types.saveCardType(otherType));
  ASSERT_EQ(sqlite3_exec(inspection_,
    "INSERT INTO decks VALUES (2, 'Other', 0, 0)", nullptr, nullptr, nullptr), SQLITE_OK);
  zikron::cards::Card first{1, 1};
  zikron::cards::Card second{1, otherType.getId()};
  zikron::cards::Card third{2, 1};
  second.setFields({{fieldId, "<b>Word</b>"}});
  second.setTags({"vocabulary"});
  third.setSchedulingState(zikron::scheduling::ReviewState{.scheduledDays_=17});
  ASSERT_TRUE(repository_->saveCard(first));
  ASSERT_TRUE(repository_->saveCard(second));
  ASSERT_TRUE(repository_->saveCard(third));
  ASSERT_EQ(sqlite3_exec(inspection_,
    "UPDATE cards SET date_created=10;"
    "UPDATE cards SET date_created=5 WHERE deck_id=2", nullptr, nullptr, nullptr), SQLITE_OK);

  const auto inDeck = repository_->findCardsByDeckId(1);
  ASSERT_EQ(inDeck.size(), 2);
  std::vector<zikron::Uuid> expected{first.getId(), second.getId()};
  std::sort(expected.begin(), expected.end());
  EXPECT_EQ(inDeck[0].getId(), expected[0]);
  EXPECT_EQ(inDeck[1].getId(), expected[1]);
  const auto content = std::find_if(inDeck.begin(), inDeck.end(),
    [&](const auto& card) { return card.getId() == second.getId(); });
  ASSERT_NE(content, inDeck.end());
  EXPECT_EQ(content->getFields(), second.getFields());
  EXPECT_EQ(content->getTags(), second.getTags());
  EXPECT_EQ(content->getCardTypeId(), otherType.getId());

  const auto ofType = repository_->findCardsByCardTypeId(1);
  ASSERT_EQ(ofType.size(), 2);
  EXPECT_EQ(ofType[0].getId(), third.getId());
  EXPECT_EQ(ofType[1].getId(), first.getId());
  EXPECT_EQ(std::get<zikron::scheduling::ReviewState>(
    ofType[0].getSchedulingState().getState()).scheduledDays_, 17);
  EXPECT_TRUE(repository_->findCardsByDeckId(999).empty());
  EXPECT_TRUE(repository_->findCardsByCardTypeId(999).empty());
}

TEST_F(CardRepositoryTest, InvalidReferencesPreserveSavedContent) {
  zikron::persistence::CardTypeRepository types{*database_};
  const auto fieldId = types.findCardTypeById(1)->getFieldDefinitions().begin()->first;
  zikron::cards::Card card{1, 1};
  card.setFields({{fieldId, "Original"}});
  card.setTags({"original"});
  ASSERT_TRUE(repository_->saveCard(card));
  card.setCardTypeId(999);
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_EQ(repository_->getLastSaveError(),
            zikron::persistence::CardRepository::SaveError::MissingCardType);
  card.setCardTypeId(1);
  card.setFields({{zikron::Uuid::generateV4(), "Invalid"}});
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_EQ(repository_->getLastSaveError(),
            zikron::persistence::CardRepository::SaveError::InvalidField);

  zikron::cards::CardType other{"Other"};
  const auto foreignField = zikron::Uuid::generateV4();
  other.setFieldDefinitions({{foreignField, "Foreign"}});
  ASSERT_TRUE(types.saveCardType(other));
  card.setFields({{foreignField, "Wrong type"}});
  EXPECT_FALSE(repository_->saveCard(card));
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getCardTypeId(), 1);
  EXPECT_EQ(saved->getFields().at(fieldId), "Original");
  EXPECT_EQ(saved->getTags(), (std::set<std::string>{"original"}));
}

TEST_F(CardRepositoryTest, FailedContentSaveRollsBackAndAllowsRetry) {
  zikron::persistence::CardTypeRepository types{*database_};
  const auto fieldId = types.findCardTypeById(1)->getFieldDefinitions().begin()->first;
  zikron::cards::Card card{1, 1};
  card.setFields({{fieldId, "Original"}});
  card.setTags({"original"});
  ASSERT_TRUE(repository_->saveCard(card));
  card.setFields({{fieldId, "Changed"}});
  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  card.setSchedulingState(zikron::scheduling::ReviewState{.scheduledDays_=7});
  card.setTags({"rejected"});
  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_tag BEFORE INSERT ON card_tags"
    " BEGIN SELECT RAISE(ABORT, 'Rejected'); END", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_FALSE(repository_->saveCard(card));
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getFields().at(fieldId), "Original");
  EXPECT_EQ(saved->getTags(), (std::set<std::string>{"original"}));
  EXPECT_NE(saved->getDateModified(), card.getDateModified());
  EXPECT_TRUE(std::holds_alternative<zikron::scheduling::NewState>(
    saved->getSchedulingState().getState()));
  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_tag", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_TRUE(repository_->saveCard(card));
  EXPECT_TRUE(repository_->getLastError().empty());
}

TEST_F(CardRepositoryTest, ChangingCardTypeReplacesItsFields) {
  zikron::persistence::CardTypeRepository types{*database_};
  const auto oldField = types.findCardTypeById(1)->getFieldDefinitions().begin()->first;
  zikron::cards::CardType other{"Other"};
  const auto newField = zikron::Uuid::generateV4();
  other.setFieldDefinitions({{newField, "New"}});
  ASSERT_TRUE(types.saveCardType(other));
  zikron::cards::Card card{1, 1};
  card.setFields({{oldField, "Old"}});
  ASSERT_TRUE(repository_->saveCard(card));
  card.setCardTypeId(other.getId());
  card.setFields({{newField, "New value"}});
  ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getCardTypeId(), other.getId());
  EXPECT_EQ(saved->getFields(), card.getFields());
}

TEST_F(CardRepositoryTest, CardTypesRoundTripAndRenamesPreserveValues) {
  zikron::persistence::CardTypeRepository types{*database_};
  zikron::cards::CardType type{"Vocabulary"};
  const auto first = zikron::Uuid::generateV4();
  const auto second = zikron::Uuid::generateV4();
  type.setFieldDefinitions({{first, "Word"}, {second, "Translation"}});
  ASSERT_TRUE(types.saveCardType(type)) << types.getLastError();
  const auto typeId = type.getId();
  EXPECT_GT(typeId, 1);
  zikron::cards::Card card{1, typeId};
  card.setFields({{first, "Bonjour"}});
  ASSERT_TRUE(repository_->saveCard(card));
  type.setName("French");
  // Exchange existing names to exercise uniqueness without replacing IDs.
  type.setFieldDefinitions({{first, "Translation"}, {second, "Word"}});
  ASSERT_TRUE(types.saveCardType(type)) << types.getLastError();
  reopenDatabase();
  zikron::persistence::CardTypeRepository reopened{*database_};
  const auto loaded = reopened.findCardTypeById(typeId);
  ASSERT_TRUE(loaded);
  EXPECT_EQ(loaded->getId(), typeId);
  EXPECT_EQ(loaded->getName(), "French");
  EXPECT_EQ(loaded->getFieldDefinitions(), type.getFieldDefinitions());
  EXPECT_EQ(repository_->findCardById(card.getId())->getFields().at(first), "Bonjour");
  EXPECT_FALSE(reopened.findCardTypeById(999));
}

TEST_F(CardRepositoryTest, CardTypeFailuresAreAtomicAndDoNotAssignIds) {
  zikron::persistence::CardTypeRepository types{*database_};
  zikron::cards::CardType type{"New"};
  const auto first = zikron::Uuid::generateV4();
  const auto second = zikron::Uuid::generateV4();
  type.setFieldDefinitions({{first, "Duplicate"}, {second, "Duplicate"}});
  EXPECT_FALSE(types.saveCardType(type));
  EXPECT_EQ(type.getId(), 0);
  EXPECT_EQ(query("SELECT count(*) FROM card_types"), "1");
  type.setFieldDefinitions({{first, "First"}, {second, "Second"}});
  ASSERT_TRUE(types.saveCardType(type));
  EXPECT_TRUE(types.getLastError().empty());
  zikron::cards::Card card{1, type.getId()};
  card.setFields({{first, "Referenced"}});
  ASSERT_TRUE(repository_->saveCard(card));
  type.setName("Must roll back");
  type.setFieldDefinitions({{second, "Renamed"}});
  EXPECT_FALSE(types.saveCardType(type));
  auto saved = types.findCardTypeById(type.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getName(), "New");
  EXPECT_EQ(saved->getFieldDefinitions().at(first), "First");
  EXPECT_EQ(saved->getFieldDefinitions().at(second), "Second");

  zikron::cards::CardType other{"Other"};
  other.setFieldDefinitions({{first, "Stolen ID"}});
  EXPECT_FALSE(types.saveCardType(other));
  EXPECT_EQ(other.getId(), 0);
  EXPECT_EQ(query("SELECT count(*) FROM card_types"), "2");

  type.setName("New");
  type.setFieldDefinitions({{first, "First"}});
  ASSERT_TRUE(types.saveCardType(type));
  EXPECT_EQ(types.findCardTypeById(type.getId())->getFieldDefinitions().size(), 1);
}

TEST_F(CardRepositoryTest, ReopeningPreservesBasicTypeEditsAndDefinitionIds) {
  zikron::persistence::CardTypeRepository types{*database_};
  auto basic = types.findCardTypeById(1);
  ASSERT_TRUE(basic);
  const auto fields = basic->getFieldDefinitions();
  EXPECT_EQ(fields.size(), 2);
  basic->setName("Renamed Basic");
  basic->setFieldDefinitions({});
  ASSERT_TRUE(types.saveCardType(*basic));
  reopenDatabase();
  zikron::persistence::CardTypeRepository reopened{*database_};
  const auto loaded = reopened.findCardTypeById(1);
  ASSERT_TRUE(loaded);
  EXPECT_EQ(loaded->getName(), "Renamed Basic");
  EXPECT_TRUE(loaded->getFieldDefinitions().empty());
  EXPECT_EQ(query("SELECT count(*) FROM card_types"), "1");
}

TEST_F(CardRepositoryTest, TransactionsRollbackUncommittedChangesAndRecoverAfterErrors) {
  {
    auto transaction = database_->beginTransaction();
    auto change = database_->prepare("UPDATE card_types SET name='Temporary' WHERE id=1");
    change.execute();
  }
  EXPECT_EQ(query("SELECT name FROM card_types WHERE id=1"), "Basic");
  {
    auto transaction = database_->beginTransaction();
    EXPECT_THROW(database_->beginTransaction(), zikron::persistence::SqliteError);
    auto change = database_->prepare("UPDATE card_types SET name='Committed' WHERE id=1");
    change.execute();
    transaction.commit();
    EXPECT_THROW(transaction.commit(), std::logic_error);
  }
  EXPECT_EQ(query("SELECT name FROM card_types WHERE id=1"), "Committed");
}

TEST_F(CardRepositoryTest, ServiceRequiresAnExistingTypeAndValidDeck) {
  zikron::persistence::CardTypeRepository types{*database_};
  zikron::cards::CardService service{*repository_, types};
  EXPECT_THROW(service.createCard(1, 0, {}, {}), std::invalid_argument);
  EXPECT_THROW(service.createCard(1, 999, {}, {}), std::out_of_range);
  EXPECT_THROW(service.createCard(999, 1, {}, {}), std::out_of_range);
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "0");
  const auto card = service.createCard(1, 1, {}, {});
  EXPECT_EQ(card.getCardTypeId(), 1);
  EXPECT_TRUE(repository_->findCardById(card.getId()));
}

TEST_F(CardRepositoryTest, TypeServiceCreatesValidTypesAndPersistsRenames) {
  zikron::persistence::CardTypeRepository types{*database_};
  zikron::cards::CardTypeService service{types};
  EXPECT_THROW(service.createCardType(" ", {"Front"}), std::invalid_argument);
  EXPECT_THROW(service.createCardType("Invalid", {"Front", "Front"}), std::invalid_argument);
  EXPECT_THROW(service.createCardType("Invalid", {" "}), std::invalid_argument);
  EXPECT_EQ(query("SELECT count(*) FROM card_types"), "1");
  const auto type = service.createCardType("Vocabulary", {"Word", "Translation"});
  ASSERT_EQ(type.getFieldDefinitions().size(), 2);
  const auto first = type.getFieldDefinitions().begin()->first;
  const auto second = std::next(type.getFieldDefinitions().begin())->first;
  zikron::cards::CardService cards{*repository_, types};
  const auto card = cards.createCard(1, type.getId(), {{first, "<b>Bonjour</b>"}}, {"French"});
  const auto renamed = service.renameField(type.getId(), first, "Question");
  EXPECT_EQ(renamed.getFieldDefinitions().at(first), "Question");
  EXPECT_EQ(service.getCardTypeById(type.getId()).getFieldDefinitions(), renamed.getFieldDefinitions());
  EXPECT_EQ(cards.getCardById(card.getId()).getFields().at(first), "<b>Bonjour</b>");
  EXPECT_THROW(service.renameField(type.getId(), first, renamed.getFieldDefinitions().at(second)),
               std::invalid_argument);
  EXPECT_THROW(service.renameField(type.getId(), first, " "), std::invalid_argument);
  EXPECT_THROW(service.renameField(type.getId(), zikron::Uuid::generateV4(), "Missing"),
               std::out_of_range);
  EXPECT_EQ(service.getCardTypeById(type.getId()).getFieldDefinitions(), renamed.getFieldDefinitions());
  EXPECT_THROW(service.getCardTypeById(0), std::invalid_argument);
  EXPECT_THROW(service.getCardTypeById(999), std::out_of_range);
}

TEST_F(CardRepositoryTest, CardServiceValidatesContentAndExposesCompleteCollections) {
  zikron::persistence::CardTypeRepository types{*database_};
  zikron::cards::CardService service{*repository_, types};
  const auto fieldId = types.findCardTypeById(1)->getFieldDefinitions().begin()->first;
  auto card = service.createCard(1, 1, {{fieldId, "Original"}}, {"initial"});
  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  ASSERT_TRUE(repository_->saveCard(card));
  const auto invalidField = zikron::Uuid::generateV4();
  EXPECT_THROW(service.createCard(1, 1, {{invalidField, "Invalid"}}, {}), std::invalid_argument);
  EXPECT_THROW(service.updateCardContent(card.getId(), {{invalidField, "Invalid"}}, {}),
               std::invalid_argument);
  EXPECT_EQ(service.getCardById(card.getId()).getFields(), card.getFields());
  const auto updated = service.updateCardContent(card.getId(), {{fieldId, "<p>Updated</p>"}}, {"new"});
  EXPECT_EQ(updated.getId(), card.getId());
  EXPECT_EQ(updated.getDateCreated(), card.getDateCreated());
  EXPECT_GT(updated.getDateModified(), card.getDateModified());
  EXPECT_EQ(updated.getFields().at(fieldId), "<p>Updated</p>");
  ASSERT_EQ(service.getCardsByDeckId(1).size(), 1);
  ASSERT_EQ(service.getCardsByCardTypeId(1).size(), 1);
  EXPECT_EQ(service.getCardsByDeckId(1)[0].getTags(), updated.getTags());
  EXPECT_EQ(service.getCardsByCardTypeId(1)[0].getFields(), updated.getFields());
  EXPECT_TRUE(service.getCardsByDeckId(999).empty());
  EXPECT_TRUE(service.getCardsByCardTypeId(999).empty());
  EXPECT_THROW(service.getCardsByDeckId(0), std::invalid_argument);
  EXPECT_THROW(service.getCardsByCardTypeId(-1), std::invalid_argument);
  EXPECT_THROW(service.getCardById(zikron::Uuid::generateV4()), std::out_of_range);
  EXPECT_THROW(service.updateCardContent(zikron::Uuid::generateV4(), {}, {}), std::out_of_range);
  const auto cleared = service.updateCardContent(card.getId(), {}, {});
  EXPECT_TRUE(cleared.getFields().empty());
  EXPECT_TRUE(cleared.getTags().empty());
}

}
