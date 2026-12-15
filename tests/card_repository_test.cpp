#include <gtest/gtest.h>
#include <sqlite3.h>

#include <zikron/cards/CardService.hpp>
#include <zikron/cards/TemplateService.hpp>
#include <zikron/decks/DeckService.hpp>
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/DeckRepository.hpp>
#include <zikron/persistence/TemplateRepository.hpp>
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

TEST_F(CardRepositoryTest, UnversionedExistingSchemaIsRejected) {
  repository_.reset();
  database_.reset();
  ASSERT_EQ(sqlite3_exec(inspection_,
    "PRAGMA user_version=0; DROP TABLE cards; DROP TABLE decks; CREATE VIEW cards AS SELECT 1 AS deck_id;",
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

TEST_F(CardRepositoryTest, ImportRechecksDuplicatesAndRollsBackTheWholeBatch) {
  zikron::persistence::TemplateRepository templates{*database_};
  zikron::cards::CardService service{*repository_, templates};
  const auto basic = templates.findTemplateById(1);
  ASSERT_TRUE(basic);
  const auto front = basic->getFieldDefinitions().front().id;
  const zikron::cards::CardImport batch{1, 1, basic->getRevision(), {
    {{{front, "<b>Morgen</b>"}}, {"vocabulary"}},
    {{{front, "Abend"}}, {}},
    {{{front, "Morgen"}}, {}}
  }};

  const auto duplicates = service.previewImport(batch);
  EXPECT_EQ(duplicates, (std::vector<std::size_t>{2}));
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "0");

  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_import BEFORE INSERT ON cards WHEN NEW.sort_field='Abend' "
    "BEGIN SELECT RAISE(ABORT, 'forced import failure'); END", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(service.importCards(batch, duplicates, {}), std::runtime_error);
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "0");

  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_import", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_EQ(service.importCards(batch, duplicates, {}), 2u);
  EXPECT_EQ(query("SELECT count(*) FROM cards WHERE review_phase=0 AND due_date IS NULL"), "2");
  EXPECT_EQ(query("SELECT count(*) FROM cards WHERE tags='[\"vocabulary\"]'"), "1");
  EXPECT_THROW(service.importCards(batch, duplicates, {}), zikron::cards::TemplateConflict);
}

TEST_F(CardRepositoryTest, ReviewPhasesSurviveReopeningAndContentEdits) {
  using zikron::review::ReviewPhase;
  zikron::cards::Card card{1, 1};
  EXPECT_EQ(card.getReviewPhase(), ReviewPhase::New);
  for (const auto phase : {ReviewPhase::New, ReviewPhase::Learning,
                           ReviewPhase::Review}) {
    card.setReviewPhase(phase);
    if (phase == ReviewPhase::Learning) card.setLearningStep(1);
    ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
    reopenDatabase();
    EXPECT_EQ(repository_->findCardById(card.getId())->getReviewPhase(), phase);
    EXPECT_EQ(repository_->findCardById(card.getId())->getLearningStep(), card.getLearningStep());
    zikron::persistence::TemplateRepository types{*database_};
    zikron::cards::CardService service{*repository_, types};
    const auto edited = service.updateCardContent(card.getId(), {}, {"edited"});
    EXPECT_EQ(edited.getReviewPhase(), phase);
    EXPECT_EQ(edited.getLearningStep(), card.getLearningStep());
  }
  EXPECT_THROW(card.setReviewPhase(static_cast<ReviewPhase>(-1)), std::invalid_argument);
  EXPECT_THROW(card.setReviewPhase(static_cast<ReviewPhase>(3)), std::invalid_argument);
  EXPECT_NE(sqlite3_exec(inspection_, "UPDATE cards SET review_phase=3", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_EQ(query("SELECT review_phase FROM cards"), "2");
}

TEST_F(CardRepositoryTest, BrowseFiltersByEveryReviewPhase) {
  using zikron::review::ReviewPhase;
  for (const auto phase : {ReviewPhase::New, ReviewPhase::Learning, ReviewPhase::Review}) {
    zikron::cards::Card card{1, 1};
    card.setReviewPhase(phase);
    ASSERT_TRUE(repository_->saveCard(card));
    zikron::cards::BrowseQuery query;
    query.reviewPhase = phase;
    const auto result = repository_->browseCards(query);
    ASSERT_EQ(result.total, 1);
    ASSERT_EQ(result.items.size(), 1);
    EXPECT_EQ(result.items.front().id, card.getId());
  }
  zikron::cards::BrowseQuery query;
  query.reviewPhase = ReviewPhase::New;
  query.deckId = 1;
  EXPECT_THROW(repository_->browseCards(query), std::invalid_argument);
  query.deckId.reset();
  query.reviewPhase = static_cast<ReviewPhase>(3);
  EXPECT_THROW(repository_->browseCards(query), std::invalid_argument);
  query.reviewPhase = ReviewPhase::Learning;
  const auto learning = repository_->browseCards(query);
  ASSERT_EQ(learning.total, 1);
  for (const auto& row : learning.items) {
    const auto phase = repository_->findCardById(row.id)->getReviewPhase();
    EXPECT_EQ(phase, ReviewPhase::Learning);
  }
  query.page = 1;
  const auto emptyPage = repository_->browseCards(query);
  EXPECT_EQ(emptyPage.total, 1);
  EXPECT_TRUE(emptyPage.items.empty());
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

TEST_F(CardRepositoryTest, DatabaseOpenErrorsAreReported) {
  EXPECT_THROW(zikron::persistence::SqliteDatabase{directory_}, std::runtime_error);
}

TEST_F(CardRepositoryTest, CompleteCardRoundTripsAndReplacesContent) {
  zikron::persistence::TemplateRepository types{*database_};
  const auto basic = types.findTemplateById(1);
  ASSERT_TRUE(basic);
  ASSERT_EQ(basic->getFieldDefinitions().size(), 2);
  auto fields = basic->getFieldDefinitions().begin();
  const auto first = fields++->id;
  const auto second = fields->id;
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
  EXPECT_EQ(loaded->getTemplateId(), 1);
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
  EXPECT_EQ(query("SELECT count(*) FROM cards, json_each(cards.fields)"), "1");
  EXPECT_EQ(query("SELECT json_array_length(tags) FROM cards"), "1");
  card.setFields({});
  card.setTags({});
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_TRUE(repository_->findCardById(id)->getFields().empty());
  EXPECT_TRUE(repository_->findCardById(id)->getTags().empty());
  EXPECT_FALSE(repository_->findCardById(zikron::Uuid::generateV4()));
}

TEST_F(CardRepositoryTest, CollectionQueriesFilterAndOrderCompleteCards) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::Template otherType{"Vocabulary"};
  const auto fieldId = zikron::Uuid::generateV4();
  otherType.setFieldDefinitions({{fieldId, "Word"}});
  otherType.setSortFieldId(fieldId);
  ASSERT_TRUE(types.saveTemplate(otherType));
  ASSERT_EQ(sqlite3_exec(inspection_,
    "INSERT INTO deck_options_groups (id, config) SELECT 2, config FROM deck_options_groups WHERE id=1; INSERT INTO decks (id, name, date_created, date_modified, deck_options_group_id) VALUES (2, 'Other', 0, 0, 2)", nullptr, nullptr, nullptr), SQLITE_OK);
  zikron::cards::Card first{1, 1};
  zikron::cards::Card second{1, otherType.getId()};
  zikron::cards::Card third{2, 1};
  second.setFields({{fieldId, "<b>Word</b>"}});
  second.setTags({"vocabulary"});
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
  EXPECT_EQ(content->getTemplateId(), otherType.getId());

  const auto ofType = repository_->findCardsByTemplateId(1);
  ASSERT_EQ(ofType.size(), 2);
  EXPECT_EQ(ofType[0].getId(), third.getId());
  EXPECT_EQ(ofType[1].getId(), first.getId());
  EXPECT_TRUE(repository_->findCardsByDeckId(999).empty());
  EXPECT_TRUE(repository_->findCardsByTemplateId(999).empty());
}

TEST_F(CardRepositoryTest, InvalidReferencesPreserveSavedContent) {
  zikron::persistence::TemplateRepository types{*database_};
  const auto fieldId = types.findTemplateById(1)->getFieldDefinitions().begin()->id;
  zikron::cards::Card card{1, 1};
  card.setFields({{fieldId, "Original"}});
  card.setTags({"original"});
  ASSERT_TRUE(repository_->saveCard(card));
  card.setTemplateId(999);
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_EQ(repository_->getLastSaveError(),
            zikron::persistence::CardRepository::SaveError::MissingTemplate);
  card.setTemplateId(1);
  card.setFields({{zikron::Uuid::generateV4(), "Invalid"}});
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_EQ(repository_->getLastSaveError(),
            zikron::persistence::CardRepository::SaveError::InvalidField);

  zikron::cards::Template other{"Other"};
  const auto foreignField = zikron::Uuid::generateV4();
  other.setFieldDefinitions({{foreignField, "Foreign"}});
  other.setSortFieldId(foreignField);
  ASSERT_TRUE(types.saveTemplate(other));
  card.setFields({{foreignField, "Wrong type"}});
  EXPECT_FALSE(repository_->saveCard(card));
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getTemplateId(), 1);
  EXPECT_EQ(saved->getFields().at(fieldId), "Original");
  EXPECT_EQ(saved->getTags(), (std::set<std::string>{"original"}));
}

TEST_F(CardRepositoryTest, FailedContentSaveRollsBackAndAllowsRetry) {
  zikron::persistence::TemplateRepository types{*database_};
  const auto fieldId = types.findTemplateById(1)->getFieldDefinitions().begin()->id;
  zikron::cards::Card card{1, 1};
  card.setFields({{fieldId, "Original"}});
  card.setTags({"original"});
  ASSERT_TRUE(repository_->saveCard(card));
  card.setFields({{fieldId, "Changed"}});
  card.setDateModified(TimestampSecs{std::chrono::seconds{123}});
  card.setTags({"rejected"});
  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_tag BEFORE UPDATE ON cards"
    " BEGIN SELECT RAISE(ABORT, 'Rejected'); END", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_FALSE(repository_->saveCard(card));
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getFields().at(fieldId), "Original");
  EXPECT_EQ(saved->getTags(), (std::set<std::string>{"original"}));
  EXPECT_NE(saved->getDateModified(), card.getDateModified());
  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_tag", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_TRUE(repository_->saveCard(card));
  EXPECT_TRUE(repository_->getLastError().empty());
}

TEST_F(CardRepositoryTest, ChangingTemplateReplacesItsFields) {
  zikron::persistence::TemplateRepository types{*database_};
  const auto oldField = types.findTemplateById(1)->getFieldDefinitions().begin()->id;
  zikron::cards::Template other{"Other"};
  const auto newField = zikron::Uuid::generateV4();
  other.setFieldDefinitions({{newField, "New"}});
  other.setSortFieldId(newField);
  ASSERT_TRUE(types.saveTemplate(other));
  zikron::cards::Card card{1, 1};
  card.setFields({{oldField, "Old"}});
  ASSERT_TRUE(repository_->saveCard(card));
  card.setTemplateId(other.getId());
  card.setFields({{newField, "New value"}});
  ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getTemplateId(), other.getId());
  EXPECT_EQ(saved->getFields(), card.getFields());
}

TEST_F(CardRepositoryTest, TemplatesRoundTripAndRenamesPreserveValues) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::Template type{"Vocabulary"};
  const auto first = zikron::Uuid::generateV4();
  const auto second = zikron::Uuid::generateV4();
  type.setFieldDefinitions({{first, "Word"}, {second, "Translation"}});
  type.setSortFieldId(first);
  ASSERT_TRUE(types.saveTemplate(type)) << types.getLastError();
  const auto typeId = type.getId();
  EXPECT_GT(typeId, 1);
  zikron::cards::Card card{1, typeId};
  card.setFields({{first, "Bonjour"}});
  ASSERT_TRUE(repository_->saveCard(card));
  type.setName("French");
  // Exchange existing names to exercise uniqueness without replacing IDs.
  type.setFieldDefinitions({{first, "Translation"}, {second, "Word"}});
  type.setSortFieldId(first);
  ASSERT_TRUE(types.saveTemplate(type)) << types.getLastError();
  reopenDatabase();
  zikron::persistence::TemplateRepository reopened{*database_};
  const auto loaded = reopened.findTemplateById(typeId);
  ASSERT_TRUE(loaded);
  EXPECT_EQ(loaded->getId(), typeId);
  EXPECT_EQ(loaded->getName(), "French");
  EXPECT_EQ(loaded->getFieldDefinitions(), type.getFieldDefinitions());
  EXPECT_EQ(repository_->findCardById(card.getId())->getFields().at(first), "Bonjour");
  EXPECT_FALSE(reopened.findTemplateById(999));
}

TEST_F(CardRepositoryTest, TemplateFailuresAreAtomicAndDoNotAssignIds) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::Template type{"New"};
  const auto first = zikron::Uuid::generateV4();
  const auto second = zikron::Uuid::generateV4();
  type.setFieldDefinitions({{first, "Duplicate"}, {second, "Duplicate"}});
  type.setSortFieldId(first);
  EXPECT_FALSE(types.saveTemplate(type));
  EXPECT_EQ(type.getId(), 0);
  EXPECT_EQ(query("SELECT count(*) FROM templates"), "1");
  type.setFieldDefinitions({{first, "First"}, {second, "Second"}});
  type.setSortFieldId(first);
  ASSERT_TRUE(types.saveTemplate(type));
  EXPECT_TRUE(types.getLastError().empty());
  zikron::cards::Card card{1, type.getId()};
  card.setFields({{first, "Referenced"}});
  ASSERT_TRUE(repository_->saveCard(card));
  type.setName("Must roll back");
  type.setFieldDefinitions({{second, "Renamed"}});
  type.setSortFieldId(second);
  EXPECT_FALSE(types.saveTemplate(type));
  auto saved = types.findTemplateById(type.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getName(), "New");
  EXPECT_EQ(saved->getFieldDefinitions().at(0).name, "First");
  EXPECT_EQ(saved->getFieldDefinitions().at(1).name, "Second");

  zikron::cards::Template other{"Other"};
  other.setFieldDefinitions({{first, "Stolen ID"}});
  other.setSortFieldId(first);
  EXPECT_FALSE(types.saveTemplate(other));
  EXPECT_EQ(other.getId(), 0);
  EXPECT_EQ(query("SELECT count(*) FROM templates"), "2");

  type.setName("New");
  type.setFieldDefinitions({{first, "First"}});
  type.setSortFieldId(first);
  ASSERT_TRUE(types.saveTemplate(type));
  EXPECT_EQ(types.findTemplateById(type.getId())->getFieldDefinitions().size(), 1);
}

TEST_F(CardRepositoryTest, UpgradePreservesEditedBasicAndRestoresBuiltIn) {
  ASSERT_EQ(sqlite3_exec(inspection_,
    "DROP TABLE template_metadata; UPDATE templates SET name='My Basic' WHERE id=1; PRAGMA user_version=11;",
    nullptr, nullptr, nullptr), SQLITE_OK);
  const auto front = zikron::Uuid::fromString(query("SELECT id FROM template_fields WHERE position=0"));
  zikron::cards::Card card{1, 1};
  card.setFields({{front, "Keep this"}});
  ASSERT_TRUE(repository_->saveCard(card));

  reopenDatabase();
  zikron::persistence::TemplateRepository types{*database_};
  const auto original = types.findTemplateById(1);
  ASSERT_TRUE(original);
  EXPECT_EQ(original->getName(), "My Basic");
  EXPECT_FALSE(original->isBuiltIn());
  EXPECT_EQ(repository_->findCardById(card.getId())->getFields().at(front), "Keep this");
  const auto basicId = std::stoll(query("SELECT template_id FROM template_metadata WHERE built_in_key='basic'"));
  auto basic = types.findTemplateById(basicId);
  ASSERT_TRUE(basic);
  EXPECT_EQ(basic->getName(), "Basic");
  EXPECT_TRUE(basic->isBuiltIn());
  EXPECT_EQ(basic->getFieldDefinitions().size(), 2);
  basic->setName("Edited Basic");
  ASSERT_TRUE(types.saveTemplate(*basic));
  const auto editedBasic = types.findTemplateById(basicId);
  ASSERT_TRUE(editedBasic);
  EXPECT_EQ(editedBasic->getName(), "Edited Basic");
  EXPECT_TRUE(editedBasic->isBuiltIn());
  EXPECT_THROW(types.deleteTemplate(basicId), std::invalid_argument);
}

TEST_F(CardRepositoryTest, TransactionsRollbackUncommittedChangesAndRecoverAfterErrors) {
  {
    auto transaction = database_->beginTransaction();
    auto change = database_->prepare("UPDATE templates SET name='Temporary' WHERE id=1");
    change.execute();
  }
  EXPECT_EQ(query("SELECT name FROM templates WHERE id=1"), "Basic");
  {
    auto transaction = database_->beginTransaction();
    EXPECT_THROW(database_->beginTransaction(), zikron::persistence::SqliteError);
    auto change = database_->prepare("UPDATE templates SET name='Committed' WHERE id=1");
    change.execute();
    transaction.commit();
    EXPECT_THROW(transaction.commit(), std::logic_error);
  }
  EXPECT_EQ(query("SELECT name FROM templates WHERE id=1"), "Committed");
}

TEST_F(CardRepositoryTest, ServiceRequiresAnExistingTypeAndValidDeck) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::CardService service{*repository_, types};
  EXPECT_THROW(service.createCard(1, 0, {}, {}), std::invalid_argument);
  EXPECT_THROW(service.createCard(1, 999, {}, {}), std::out_of_range);
  EXPECT_THROW(service.createCard(999, 1, {}, {}), std::out_of_range);
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "0");
  const auto card = service.createCard(1, 1, {}, {});
  EXPECT_EQ(card.getTemplateId(), 1);
  EXPECT_TRUE(repository_->findCardById(card.getId()));
}

TEST_F(CardRepositoryTest, TypeServiceCreatesValidTypesAndPersistsRenames) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  EXPECT_THROW(service.createTemplate(" ", {"Front"}), std::invalid_argument);
  EXPECT_THROW(service.createTemplate("Invalid", {"Front", "Front"}), std::invalid_argument);
  EXPECT_THROW(service.createTemplate("Invalid", {" "}), std::invalid_argument);
  EXPECT_EQ(query("SELECT count(*) FROM templates"), "1");
  const auto type = service.createTemplate("Vocabulary", {"Word", "Translation"});
  ASSERT_EQ(type.getFieldDefinitions().size(), 2);
  const auto first = type.getFieldDefinitions().begin()->id;
  const auto second = std::next(type.getFieldDefinitions().begin())->id;
  zikron::cards::CardService cards{*repository_, types};
  const auto card = cards.createCard(1, type.getId(), {{first, "<b>Bonjour</b>"}}, {"French"});
  const auto renamed = service.renameField(type.getId(), first, "Question");
  EXPECT_EQ(renamed.getFieldDefinitions().at(0).name, "Question");
  EXPECT_EQ(service.getTemplateById(type.getId()).getFieldDefinitions(), renamed.getFieldDefinitions());
  EXPECT_EQ(cards.getCardById(card.getId()).getFields().at(first), "<b>Bonjour</b>");
  EXPECT_THROW(service.renameField(type.getId(), first, renamed.getFieldDefinitions().at(1).name),
               std::invalid_argument);
  EXPECT_THROW(service.renameField(type.getId(), first, " "), std::invalid_argument);
  EXPECT_THROW(service.renameField(type.getId(), zikron::Uuid::generateV4(), "Missing"),
               std::out_of_range);
  EXPECT_EQ(service.getTemplateById(type.getId()).getFieldDefinitions(), renamed.getFieldDefinitions());
  EXPECT_THROW(service.getTemplateById(0), std::invalid_argument);
  EXPECT_THROW(service.getTemplateById(999), std::out_of_range);
}

TEST_F(CardRepositoryTest, CardServiceValidatesContentAndExposesCompleteCollections) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::CardService service{*repository_, types};
  const auto fieldId = types.findTemplateById(1)->getFieldDefinitions().begin()->id;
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
  ASSERT_EQ(service.getCardsByTemplateId(1).size(), 1);
  EXPECT_EQ(service.getCardsByDeckId(1)[0].getTags(), updated.getTags());
  EXPECT_EQ(service.getCardsByTemplateId(1)[0].getFields(), updated.getFields());
  EXPECT_TRUE(service.getCardsByDeckId(999).empty());
  EXPECT_TRUE(service.getCardsByTemplateId(999).empty());
  EXPECT_THROW(service.getCardsByDeckId(0), std::invalid_argument);
  EXPECT_THROW(service.getCardsByTemplateId(-1), std::invalid_argument);
  EXPECT_THROW(service.getCardById(zikron::Uuid::generateV4()), std::out_of_range);
  EXPECT_THROW(service.updateCardContent(zikron::Uuid::generateV4(), {}, {}), std::out_of_range);
  const auto cleared = service.updateCardContent(card.getId(), {}, {});
  EXPECT_TRUE(cleared.getFields().empty());
  EXPECT_TRUE(cleared.getTags().empty());
}


TEST_F(CardRepositoryTest, SchemaHasOnlyTheAgreedTablesAndColumns) {
  EXPECT_EQ(query("SELECT group_concat(name, ',') FROM (SELECT name FROM sqlite_master WHERE type='table' ORDER BY name)"),
            "card_browse_text,cards,deck_options_groups,decks,review_history,template_fields,template_metadata,templates");
  EXPECT_EQ(query("SELECT group_concat(name, ',') FROM pragma_table_info('cards')"),
            "id,deck_id,date_created,date_modified,template_id,fields,tags,sort_field,review_phase,learning_step,memory_state,due_date,last_review_date");
  EXPECT_EQ(query("SELECT group_concat(name, ',') FROM pragma_table_info('card_browse_text')"),
            "card_id,answer,search_sort_field,search_answer");
  EXPECT_EQ(query("SELECT group_concat(name, ',') FROM pragma_table_info('review_history')"),
            "id,card_id,review_date,grade,previous_phase,completed_phase");
  EXPECT_EQ(query("PRAGMA user_version"), "13");
  EXPECT_EQ(query("SELECT group_concat(name, ',') FROM (SELECT name FROM template_fields WHERE template_id=1 ORDER BY position)"),
            "Front,Back");
  EXPECT_EQ(query("SELECT f.name FROM templates t JOIN template_fields f ON f.id=t.sort_field_id WHERE t.id=1"),
            "Front");
}

TEST_F(CardRepositoryTest, UpgradeTwelveRenamesTemplateTablesAndPreservesCards) {
  zikron::persistence::TemplateRepository templates{*database_};
  zikron::cards::TemplateService service{templates};
  const auto custom = service.duplicateTemplate(1, "Vocabulary");
  const auto field = custom.getFieldDefinitions().front().id;
  zikron::cards::Card card{1, custom.getId()};
  card.setFields({{field, "Bonjour"}});
  ASSERT_TRUE(repository_->saveCard(card));
  ASSERT_EQ(sqlite3_exec(inspection_, R"sql(
    INSERT INTO review_history (id, card_id, review_date, grade) SELECT id, id, 100, 3 FROM cards;
    ALTER TABLE templates RENAME TO card_types;
    ALTER TABLE template_fields RENAME TO card_type_fields;
    ALTER TABLE card_type_fields RENAME COLUMN template_id TO card_type_id;
    ALTER TABLE template_metadata RENAME TO card_type_metadata;
    ALTER TABLE card_type_metadata RENAME COLUMN template_id TO card_type_id;
    ALTER TABLE cards RENAME COLUMN template_id TO card_type_id;
    DROP INDEX cards_template_id;
    CREATE INDEX cards_card_type_id ON cards(card_type_id, date_created, id);
    PRAGMA user_version=12;
  )sql", nullptr, nullptr, nullptr), SQLITE_OK);

  reopenDatabase();
  zikron::persistence::TemplateRepository reopened{*database_};
  ASSERT_TRUE(reopened.findTemplateById(1)->isBuiltIn());
  const auto saved = reopened.findTemplateById(custom.getId());
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved->getRevision(), custom.getRevision());
  EXPECT_EQ(saved->getFieldDefinitions(), custom.getFieldDefinitions());
  const auto loaded = repository_->findCardById(card.getId());
  ASSERT_TRUE(loaded);
  EXPECT_EQ(loaded->getTemplateId(), custom.getId());
  EXPECT_EQ(loaded->getFields().at(field), "Bonjour");
  EXPECT_EQ(query("SELECT count(*) FROM review_history"), "1");
  EXPECT_EQ(query("SELECT count(*) FROM sqlite_schema WHERE name LIKE '%card_type%'"), "0");
}

TEST_F(CardRepositoryTest, UnsupportedVersionLeavesExistingDataUntouched) {
  repository_.reset();
  database_.reset();
  ASSERT_EQ(sqlite3_exec(inspection_, "PRAGMA user_version=99", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(zikron::persistence::SqliteDatabase{path_}, std::runtime_error);
  EXPECT_EQ(query("PRAGMA user_version"), "99");
  EXPECT_EQ(query("SELECT name FROM templates WHERE id=1"), "Basic");
}

TEST_F(CardRepositoryTest, SortFieldExtractsTextAndFollowsContentChanges) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::CardService service{*repository_, types};
  const auto front = types.findTemplateById(1)->getFieldDefinitions().front().id;
  const std::string html = "<p>  caf&#233;&nbsp;&amp; <b>Tea</b></p><div>שלום<br>世界</div>"
    "<!-- hidden --><script>hidden</script><style>hidden</style>";
  auto card = service.createCard(1, 1, {{front, html}}, {});
  EXPECT_EQ(card.getSortField(), "café & Tea שלום 世界");
  EXPECT_EQ(card.getFields().at(front), html);
  EXPECT_EQ(query("SELECT sort_field FROM cards"), card.getSortField());
  auto updated = service.updateCardContent(card.getId(), {{front, "<b>New</b> value"}}, {});
  EXPECT_EQ(updated.getSortField(), "New value");
  EXPECT_EQ(service.updateCardContent(card.getId(), {}, {}).getSortField(), "");
}

TEST_F(CardRepositoryTest, ReorderAndRenameDoNotRewriteCardsOrChangeSortSelection) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  const auto basic = service.duplicateTemplate(1, "Custom");
  const auto typeId = basic.getId();
  const auto front = basic.getFieldDefinitions()[0].id;
  const auto back = basic.getFieldDefinitions()[1].id;
  zikron::cards::Card card{1, typeId};
  card.setFields({{front, "Question"}, {back, "Answer"}});
  ASSERT_TRUE(repository_->saveCard(card));
  const auto storedJson = query("SELECT fields FROM cards");
  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_card_rewrite BEFORE UPDATE ON cards BEGIN SELECT RAISE(ABORT, 'Unexpected rewrite'); END",
    nullptr, nullptr, nullptr), SQLITE_OK);
  const auto reordered = service.reorderFields(typeId, {back, front});
  EXPECT_EQ(reordered.getFieldDefinitions()[0].id, back);
  EXPECT_EQ(reordered.getSortFieldId(), front);
  service.renameField(typeId, front, "Prompt");
  EXPECT_EQ(query("SELECT fields FROM cards"), storedJson);
  EXPECT_EQ(repository_->findCardById(card.getId())->getDateModified(), card.getDateModified());
  reopenDatabase();
  zikron::persistence::TemplateRepository reopened{*database_};
  const auto saved = reopened.findTemplateById(typeId);
  EXPECT_EQ(saved->getFieldDefinitions()[0].id, back);
  EXPECT_EQ(saved->getFieldDefinitions()[1].name, "Prompt");
  EXPECT_EQ(saved->getSortFieldId(), front);
}

TEST_F(CardRepositoryTest, SortSelectionRefreshesAllCardsWithoutChangingContentOrDates) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  const auto basic = service.duplicateTemplate(1, "Custom");
  const auto typeId = basic.getId();
  const auto front = basic.getFieldDefinitions()[0].id;
  const auto back = basic.getFieldDefinitions()[1].id;
  zikron::cards::Card first{1, typeId}, second{1, typeId};
  first.setFields({{front, "Z"}, {back, "<b>A</b>"}});
  second.setFields({{front, "B"}});
  ASSERT_TRUE(repository_->saveCard(first));
  ASSERT_TRUE(repository_->saveCard(second));
  service.setSortField(typeId, back);
  auto saved = repository_->findCardById(first.getId());
  EXPECT_EQ(saved->getSortField(), "A");
  EXPECT_EQ(saved->getFields(), first.getFields());
  EXPECT_EQ(saved->getDateModified(), first.getDateModified());
  EXPECT_EQ(repository_->findCardById(second.getId())->getSortField(), "");
  // A card loaded before the setting change also uses the current definition when saved.
  ASSERT_TRUE(repository_->saveCard(first));
  EXPECT_EQ(first.getSortField(), "A");
}

TEST_F(CardRepositoryTest, SortSelectionRollsBackAllCachesAndDefinitionOnFailure) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  const auto basic = service.duplicateTemplate(1, "Custom");
  const auto typeId = basic.getId();
  const auto front = basic.getFieldDefinitions()[0].id;
  const auto back = basic.getFieldDefinitions()[1].id;
  zikron::cards::Card first{1, typeId}, second{1, typeId};
  first.setFields({{front, "old"}, {back, "new"}});
  second.setFields(first.getFields());
  ASSERT_TRUE(repository_->saveCard(first));
  ASSERT_TRUE(repository_->saveCard(second));
  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_second_cache BEFORE UPDATE ON cards "
    "WHEN (SELECT count(*) FROM cards WHERE sort_field='new')=1 "
    "BEGIN SELECT RAISE(ABORT, 'Rejected'); END", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(service.setSortField(typeId, back), std::runtime_error);
  EXPECT_EQ(service.getTemplateById(typeId).getSortFieldId(), front);
  EXPECT_EQ(query("SELECT count(*) FROM cards WHERE sort_field='old'"), "2");
  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_second_cache", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_NO_THROW(service.setSortField(typeId, back));
  EXPECT_EQ(query("SELECT count(*) FROM cards WHERE sort_field='new'"), "2");
}

TEST_F(CardRepositoryTest, InvalidFieldSettingsLeaveDefinitionsUnchanged) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  const auto original = service.duplicateTemplate(1, "Custom");
  const auto typeId = original.getId();
  const auto first = original.getFieldDefinitions()[0].id;
  const auto second = original.getFieldDefinitions()[1].id;
  const auto foreign = service.createTemplate("Other", {"Other"}).getFieldDefinitions()[0].id;
  EXPECT_THROW(service.reorderFields(typeId, {first}), std::invalid_argument);
  EXPECT_THROW(service.reorderFields(typeId, {first, first}), std::invalid_argument);
  EXPECT_THROW(service.reorderFields(typeId, {first, foreign}), std::invalid_argument);
  EXPECT_THROW(service.reorderFields(typeId, {first, second, foreign}), std::invalid_argument);
  EXPECT_THROW(service.setSortField(typeId, foreign), std::invalid_argument);
  EXPECT_EQ(service.getTemplateById(typeId).getFieldDefinitions(), original.getFieldDefinitions());
  EXPECT_EQ(service.getTemplateById(typeId).getSortFieldId(), first);
  const auto empty = service.createTemplate("Empty", {});
  EXPECT_FALSE(empty.getSortFieldId());
  EXPECT_TRUE(service.reorderFields(empty.getId(), {}).getFieldDefinitions().empty());
  EXPECT_THROW(service.setSortField(empty.getId(), first), std::invalid_argument);
}

TEST_F(CardRepositoryTest, EmptyStoredValueStillPreventsDefinitionRemoval) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  auto type = service.duplicateTemplate(1, "Custom");
  const auto typeId = type.getId();
  const auto front = type.getFieldDefinitions()[0];
  const auto back = type.getFieldDefinitions()[1];
  zikron::cards::Card card{1, typeId};
  card.setFields({{back.id, ""}});
  ASSERT_TRUE(repository_->saveCard(card));
  type.setFieldDefinitions({front});
  EXPECT_FALSE(types.saveTemplate(type));
  EXPECT_EQ(types.findTemplateById(typeId)->getFieldDefinitions().size(), 2);
  card.setFields({});
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_TRUE(types.saveTemplate(type));
}

TEST_F(CardRepositoryTest, JsonTypesAndMemoryStateAreValidated) {
  zikron::cards::Card card{1, 1};
  ASSERT_TRUE(repository_->saveCard(card));
  ASSERT_EQ(sqlite3_exec(inspection_, "UPDATE cards SET fields='[]'", nullptr, nullptr, nullptr), SQLITE_CONSTRAINT);
  ASSERT_EQ(sqlite3_exec(inspection_, "UPDATE cards SET tags='{}'", nullptr, nullptr, nullptr), SQLITE_CONSTRAINT);
  ASSERT_EQ(sqlite3_exec(inspection_, "UPDATE cards SET fields='invalid'", nullptr, nullptr, nullptr), SQLITE_CONSTRAINT);
  card.setMemoryState(zikron::review::MemoryState{1, 2, 3});
  EXPECT_FALSE(repository_->saveCard(card));
  card.setLastReviewDate(TimestampSecs{std::chrono::seconds{100}});
  card.setDueDate(TimestampSecs{std::chrono::seconds{200}});
  card.setMemoryState(zikron::review::MemoryState{1.123456789012345, 2.987654321098765, 3.123456789012345});
  ASSERT_TRUE(repository_->saveCard(card));
  reopenDatabase();
  auto saved = repository_->findCardById(card.getId());
  EXPECT_DOUBLE_EQ(saved->getMemoryState()->s_long, card.getMemoryState()->s_long);
  EXPECT_DOUBLE_EQ(saved->getMemoryState()->s_short, card.getMemoryState()->s_short);
  EXPECT_DOUBLE_EQ(saved->getMemoryState()->d, card.getMemoryState()->d);
  EXPECT_EQ(saved->getLastReviewDate(), card.getLastReviewDate());
  EXPECT_EQ(saved->getDueDate(), card.getDueDate());
  card.setMemoryState(zikron::review::MemoryState{std::numeric_limits<double>::infinity(), 1, 3});
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_DOUBLE_EQ(repository_->findCardById(card.getId())->getMemoryState()->s_long, saved->getMemoryState()->s_long);
  ASSERT_EQ(sqlite3_exec(inspection_, "UPDATE cards SET tags='[1]'", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(repository_->findCardById(card.getId()), std::runtime_error);
  ASSERT_EQ(sqlite3_exec(inspection_, "UPDATE cards SET tags='[]', memory_state='{}'", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(repository_->findCardById(card.getId()), std::runtime_error);
}
TEST_F(CardRepositoryTest, BrowseSortsMemoryValuesAcrossPagesWithMissingValuesLast) {
  struct RatedCard {
    zikron::Uuid id;
    zikron::review::MemoryState memory;
  };
  std::vector<RatedCard> rated;
  for (int i = 0; i < 52; ++i) {
    zikron::cards::Card card{1, 1};
    const zikron::review::MemoryState memory{2.0 + i / 2, 0.1 + (51 - i) / 4.0, 1.0 + i % 10};
    card.setMemoryState(memory);
    card.setLastReviewDate(TimestampSecs{std::chrono::seconds{100}});
    card.setDueDate(TimestampSecs{std::chrono::seconds{200}});
    card.setTags({"sortable"});
    ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
    rated.push_back({card.getId(), memory});
  }
  zikron::cards::Card unrated{1, 1};
  ASSERT_TRUE(repository_->saveCard(unrated)) << repository_->getLastError();

  using State = zikron::review::MemoryState;
  const std::map<std::string, double State::*> keys{
    {"longStability", &State::s_long}, {"shortStability", &State::s_short}, {"difficulty", &State::d}};
  for (const auto& [key, member] : keys) {
    for (const bool descending : {false, true}) {
      std::ranges::sort(rated, [&](const RatedCard& left, const RatedCard& right) {
        const auto lhs = left.memory.*member;
        const auto rhs = right.memory.*member;
        if (lhs == rhs) return left.id < right.id;
        return descending ? lhs > rhs : lhs < rhs;
      });
      zikron::cards::BrowseQuery query{.sort = key, .descending = descending};
      const auto first = repository_->browseCards(query);
      ASSERT_EQ(first.total, 53);
      ASSERT_EQ(first.items.size(), 50);
      for (std::size_t index = 0; index < first.items.size(); ++index) {
        EXPECT_EQ(first.items[index].id, rated[index].id);
      }
      EXPECT_EQ(first.items.front().deckName, "Default");
      EXPECT_EQ(first.items.front().templateName, "Basic");
      EXPECT_TRUE(first.items.front().tags.contains("sortable"));
      ASSERT_TRUE(first.items.front().memoryState);
      EXPECT_DOUBLE_EQ(first.items.front().memoryState.value().*member, rated.front().memory.*member);

      query.page = 1;
      const auto second = repository_->browseCards(query);
      ASSERT_EQ(second.items.size(), 3);
      EXPECT_EQ(second.items[0].id, rated[50].id);
      EXPECT_EQ(second.items[1].id, rated[51].id);
      EXPECT_EQ(second.items[2].id, unrated.getId());
      EXPECT_FALSE(second.items[2].memoryState);
    }
  }
}

TEST_F(CardRepositoryTest, BrowseSortFieldGroupsCaseVariantsAcrossPages) {
  zikron::persistence::TemplateRepository templates{*database_};
  zikron::cards::CardService service{*repository_, templates};
  const auto front = templates.findTemplateById(1)->getFieldDefinitions().front().id;
  for (int i = 0; i < 46; ++i) {
    service.createCard(1, 1, {{front, "armut"}}, {});
  }
  for (const auto* text : {"deniz", "Dünya Kupası", "Umit", "üzüm"}) {
    service.createCard(1, 1, {{front, text}}, {});
  }
  const auto uppercase = service.createCard(1, 1, {{front, "Ümit"}}, {}).getId();
  const auto lowercase = service.createCard(1, 1, {{front, "ümit"}}, {}).getId();

  auto removeBrowseText = database_->prepare("DELETE FROM card_browse_text WHERE card_id=?1");
  removeBrowseText.bindText(1, lowercase.toString());
  removeBrowseText.execute();

  const auto first = service.browseCards({});
  const auto second = service.browseCards({.page = 1});
  ASSERT_EQ(first.total, 52);
  ASSERT_EQ(first.items.size(), 50);
  ASSERT_EQ(second.items.size(), 2);
  EXPECT_EQ(first.items[46].sortField, "deniz");
  EXPECT_EQ(first.items[47].sortField, "Dünya Kupası");
  EXPECT_EQ(first.items[48].sortField, "Umit");
  EXPECT_EQ(first.items.back().id, std::min(uppercase, lowercase));
  EXPECT_EQ(second.items.front().id, std::max(uppercase, lowercase));
  EXPECT_EQ(first.items.back().sortField, uppercase < lowercase ? "Ümit" : "ümit");
  EXPECT_EQ(second.items.front().sortField, uppercase < lowercase ? "ümit" : "Ümit");
  EXPECT_EQ(second.items.back().sortField, "üzüm");

  const auto descending = service.browseCards({.descending = true});
  ASSERT_EQ(descending.items.size(), 50);
  EXPECT_EQ(descending.items[0].sortField, "üzüm");
  EXPECT_EQ(descending.items[1].id, first.items.back().id);
  EXPECT_EQ(descending.items[2].id, second.items.front().id);
}

TEST_F(CardRepositoryTest, BrowseDeckAndTemplateNamesGroupUnicodeCaseVariants) {
  zikron::persistence::DeckRepository deckRepository{*database_};
  zikron::decks::DeckService decks{deckRepository};
  zikron::persistence::TemplateRepository templates{*database_};
  zikron::cards::TemplateService templateService{templates};
  zikron::cards::CardService service{*repository_, templates};

  const auto createCard = [&](const std::string& name) {
    const auto deck = decks.createDeck(name);
    const auto type = templateService.createTemplate(name, {"Front"});
    const auto field = type.getFieldDefinitions().front().id;
    return service.createCard(deck.getId(), type.getId(), {{field, "card"}}, {}).getId();
  };
  const auto accented = createCard("Ümit");
  const auto other = createCard("üzüm");
  const auto lower = createCard("ümit");
  const auto plain = createCard("Umit");

  for (const auto* column : {"deckName", "templateName"}) {
    SCOPED_TRACE(column);
    const auto page = service.browseCards({.sort = column});
    ASSERT_EQ(page.items.size(), 4);
    EXPECT_EQ(page.items[0].id, plain);
    EXPECT_EQ(page.items[1].id, std::min(accented, lower));
    EXPECT_EQ(page.items[2].id, std::max(accented, lower));
    EXPECT_EQ(page.items[3].id, other);
  }
}

TEST_F(CardRepositoryTest, BrowseSearchMatchesLiteralUnicodePhrasesInFullPlainText) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService typeService{types};
  zikron::cards::CardService service{*repository_, types};
  const auto type = typeService.getTemplateById(1);
  const auto front = type.getFieldDefinitions()[0].id;
  const auto back = type.getFieldDefinitions()[1].id;
  const auto id = service.createCard(1, 1, {
    {front, "SCHÖN green"},
    {back, "<p title=hidden>apple</p>" + std::string(260, 'x') + " <b>20%_</b> tag:French café רִ"}
  }, {"metadata-only"}).getId();
  service.createCard(1, 1, {{front, "schon red"}, {back, "pear"}}, {});

  for (const auto* phrase : {"schön", "schön", "GREEN", "20%_", "tag:French", "CAFÉ", "רִ"}) {
    zikron::cards::BrowseQuery query{.search = phrase};
    const auto page = service.browseCards(query);
    ASSERT_EQ(page.total, 1) << phrase;
    EXPECT_EQ(page.items.front().id, id) << phrase;
    EXPECT_EQ(page.items.front().answer.find("20%_"), std::string::npos);
  }
  for (const auto* phrase : {"green apple", "metadata-only", "hidden", "cafe", "ר", "20%X"}) {
    EXPECT_EQ(service.browseCards({.search = phrase}).total, 0) << phrase;
  }
  const auto unaccented = service.browseCards({.search = "schon"});
  ASSERT_EQ(unaccented.total, 1);
  EXPECT_NE(unaccented.items.front().id, id);
}

TEST_F(CardRepositoryTest, BrowseSearchSharesFilteredPaginationAndBulkSelection) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService typeService{types};
  zikron::cards::CardService service{*repository_, types};
  const auto type = typeService.getTemplateById(1);
  const auto front = type.getFieldDefinitions()[0].id;
  std::set<zikron::Uuid> expected;
  for (int i = 0; i < 53; ++i) {
    expected.insert(service.createCard(1, 1, {{front, "green apple"}}, {"fruit"}).getId());
  }
  service.createCard(1, 1, {{front, "green apple"}}, {"other"});
  service.createCard(1, 1, {{front, "green pear"}}, {"fruit"});

  zikron::cards::BrowseQuery query{.tag = "fruit", .search = "green apple"};
  const auto first = service.browseCards(query);
  ASSERT_EQ(first.total, 53);
  ASSERT_EQ(first.items.size(), 50);
  query.page = 1;
  const auto second = service.browseCards(query);
  ASSERT_EQ(second.items.size(), 3);
  const auto omitted = second.items.back().id;
  expected.erase(omitted);
  const auto selected = service.getMatchingCardIds(query, {omitted});
  EXPECT_EQ(std::set(selected.begin(), selected.end()), expected);
}

TEST_F(CardRepositoryTest, BrowseSearchBackfillsAndRefreshesAfterContentAndFieldOrderChanges) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService typeService{types};
  zikron::cards::CardService service{*repository_, types};
  const auto type = typeService.createTemplate("Vocabulary", {"Question", "Answer", "Hint"});
  const auto first = type.getFieldDefinitions()[0].id;
  const auto second = type.getFieldDefinitions()[1].id;
  const auto third = type.getFieldDefinitions()[2].id;
  auto card = service.createCard(1, type.getId(), {
    {first, "question"}, {second, "original answer"}, {third, "hint"}
  }, {});
  const auto id = card.getId();

  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TABLE card_browse_text; PRAGMA user_version=10",
                        nullptr, nullptr, nullptr), SQLITE_OK);
  reopenDatabase();
  EXPECT_EQ(query("PRAGMA user_version"), "13");
  const auto backfilled = repository_->browseCards({.search = "original answer"});
  ASSERT_EQ(backfilled.items.size(), 1);
  EXPECT_EQ(backfilled.items.front().id, id);

  zikron::persistence::TemplateRepository reopenedTypes{*database_};
  zikron::cards::TemplateService reopenedTypeService{reopenedTypes};
  zikron::cards::CardService reopenedService{*repository_, reopenedTypes};
  reopenedService.updateCardContent(id, {{first, "question"}, {second, "new answer"}, {third, "hint"}}, {});
  EXPECT_EQ(repository_->browseCards({.search = "original answer"}).total, 0);
  EXPECT_EQ(repository_->browseCards({.search = "new answer"}).total, 1);
  reopenedTypeService.reorderFields(type.getId(), {second, first, third});
  EXPECT_EQ(repository_->browseCards({.search = "new answer"}).total, 0);
  reopenedTypeService.setSortField(type.getId(), second);
  EXPECT_EQ(repository_->browseCards({.search = "new answer"}).total, 1);
}

TEST_F(CardRepositoryTest, BrowseQuestionUsesFrontFieldsIndependentlyOfSortField) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService typeService{types};
  zikron::cards::CardService service{*repository_, types};
  const auto type = typeService.createTemplate("Vocabulary", {"Term", "Hint", "Translation"});
  const auto term = type.getFieldDefinitions()[0].id;
  const auto hint = type.getFieldDefinitions()[1].id;
  const auto translation = type.getFieldDefinitions()[2].id;
  typeService.setSortField(type.getId(), translation);
  service.createCard(1, type.getId(), {{term, "<b>rimon</b>"}, {hint, "Hebrew"}, {translation, "pomegranate"}}, {});

  const auto original = service.browseCards({});
  ASSERT_EQ(original.items.size(), 1);
  EXPECT_EQ(original.items.front().question, "rimon");
  EXPECT_EQ(original.items.front().sortField, "pomegranate");

  typeService.setFrontFields(type.getId(), {hint, term});
  const auto updated = service.browseCards({});
  ASSERT_EQ(updated.items.size(), 1);
  EXPECT_EQ(updated.items.front().question, "rimon · Hebrew");
  EXPECT_EQ(updated.items.front().answer, original.items.front().answer);
  EXPECT_EQ(updated.items.front().sortField, "pomegranate");
}

TEST_F(CardRepositoryTest, TemplateManagerSavesAndDeletesAtomically) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  const auto starter = service.getTemplateById(1);
  auto type = service.duplicateTemplate(1, "Hebrew");
  const auto id = type.getId();
  const auto front = type.getFieldDefinitions()[0].id;
  const auto back = type.getFieldDefinitions()[1].id;
  EXPECT_NE(front, starter.getFieldDefinitions()[0].id);
  EXPECT_EQ(type.getSortFieldId(), front);
  EXPECT_FALSE(type.isBuiltIn());
  const auto renamedBasic = service.renameTemplate(1, "Changed");
  EXPECT_EQ(renamedBasic.getName(), "Changed");
  const auto basicFront = starter.getFieldDefinitions()[0].id;
  const auto basicBack = starter.getFieldDefinitions()[1].id;
  const zikron::cards::TemplateDraft basicDraft{"Changed", {{basicFront, "Question"}, {basicBack, "Back"}}, 0, {0}};
  const auto editedBasic = service.editTemplate(1, basicDraft, renamedBasic.getRevision(), {});
  EXPECT_EQ(editedBasic.getFieldDefinitions()[0].name, "Question");
  EXPECT_EQ(editedBasic.getFrontFieldIds(), std::vector{basicFront});
  EXPECT_THROW(service.deleteTemplate(1), std::invalid_argument);

  zikron::cards::Card card{1, id};
  card.setFields({{front, "<b>rimon</b>"}, {back, "<img src='answer.png'>"}});
  ASSERT_TRUE(repository_->saveCard(card));
  zikron::cards::Card other{1, 1};
  ASSERT_TRUE(repository_->saveCard(other));
  EXPECT_EQ(service.countCardsByTemplate().at(id), 1);

  zikron::cards::TemplateDraft draft{"Hebrew updated", {{std::nullopt, "English"}, {front, "Hebrew"}}, 1, {1}};
  const auto impact = service.previewFieldRemoval(id, type.getRevision(), {back});
  EXPECT_EQ(impact.at(back), 1);
  EXPECT_THROW(service.editTemplate(id, draft, type.getRevision(), {{back, 0}}), zikron::cards::TemplateConflict);
  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_type_save BEFORE UPDATE ON templates BEGIN SELECT RAISE(ABORT, 'Rejected'); END",
    nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(service.editTemplate(id, draft, type.getRevision(), impact), std::runtime_error);
  EXPECT_EQ(repository_->findCardById(card.getId())->getFields(), card.getFields());
  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_type_save", nullptr, nullptr, nullptr), SQLITE_OK);
  const auto updated = service.editTemplate(id, draft, type.getRevision(), impact);
  EXPECT_EQ(updated.getFieldDefinitions()[1].id, front);
  EXPECT_EQ(updated.getFrontFieldIds(), std::vector{front});
  EXPECT_EQ(updated.getName(), "Hebrew updated");
  EXPECT_NE(updated.getRevision(), type.getRevision());
  EXPECT_THROW(service.editTemplate(id, draft, type.getRevision(), impact), zikron::cards::TemplateConflict);
  const auto saved = repository_->findCardById(card.getId());
  ASSERT_TRUE(saved);
  EXPECT_FALSE(saved->getFields().contains(back));
  EXPECT_EQ(saved->getFields().at(front), "<b>rimon</b>");
  EXPECT_EQ(saved->getSortField(), "rimon");
  EXPECT_EQ(saved->getDateModified(), card.getDateModified());

  ASSERT_EQ(sqlite3_exec(inspection_,
    "INSERT INTO review_history (id, card_id, review_date, grade) SELECT id, id, 100, 3 FROM cards;"
    "CREATE TRIGGER reject_type_delete BEFORE DELETE ON templates BEGIN SELECT RAISE(ABORT, 'Rejected'); END",
    nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(service.deleteTemplate(id, 0, updated.getRevision()), zikron::cards::TemplateConflict);
  EXPECT_THROW(service.deleteTemplate(id, 1, updated.getRevision()), std::runtime_error);
  EXPECT_TRUE(repository_->findCardById(card.getId()));
  EXPECT_EQ(query("SELECT count(*) FROM review_history"), "2");
  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_type_delete", nullptr, nullptr, nullptr), SQLITE_OK);
  service.deleteTemplate(id, 1, updated.getRevision());
  EXPECT_FALSE(types.findTemplateById(id));
  EXPECT_FALSE(repository_->findCardById(card.getId()));
  EXPECT_TRUE(repository_->findCardById(other.getId()));
  EXPECT_EQ(query("SELECT count(*) FROM review_history"), "1");
  EXPECT_EQ(query("SELECT count(*) FROM decks"), "1");
}

TEST_F(CardRepositoryTest, BrowsePagesFiltersAndDeletion) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService typeService{types};
  zikron::cards::CardService service{*repository_, types};
  auto type = typeService.createTemplate("Hebrew", {"Hebrew", "Transliteration", "English"});
  const auto& definitions = type.getFieldDefinitions();
  std::vector<zikron::Uuid> ids;
  for (int i = 0; i < 52; ++i) {
    auto card = service.createCard(1, type.getId(), {
      {definitions[0].id, "same"}, {definitions[1].id, "<b>rimon</b>"},
      {definitions[2].id, "pomegranate &amp; fruit"}}, {i % 2 ? "odd" : "even"});
    ids.push_back(card.getId());
  }
  std::ranges::sort(ids);
  zikron::cards::BrowseQuery query;
  auto result = service.browseCards(query);
  ASSERT_EQ(result.total, 52);
  ASSERT_EQ(result.items.size(), 50);
  EXPECT_EQ(result.items.front().id, ids.front());
  EXPECT_EQ(result.items.front().answer, "rimon · pomegranate & fruit");
  EXPECT_FALSE(result.items.front().dueDate);
  query.page = 1;
  result = service.browseCards(query);
  ASSERT_EQ(result.items.size(), 2);
  EXPECT_EQ(result.items[0].id, ids[50]);
  query.page = 0;
  query.tag = "odd";
  EXPECT_EQ(service.browseCards(query).total, 26);
  query.deckId = 1;
  EXPECT_THROW(service.browseCards(query), std::invalid_argument);
  query.tag.reset();
  EXPECT_EQ(service.browseCards(query).total, 52);
  query.deckId.reset();
  query.templateId = 1;
  EXPECT_EQ(service.browseCards(query).total, 0);
  query.templateId = type.getId();
  EXPECT_EQ(service.browseCards(query).total, 52);
  query.sort = "dueDate";
  EXPECT_EQ(service.browseCards(query).items[0].id, ids[0]);
  query.sort = "dateModified";
  query.descending = true;
  EXPECT_EQ(service.browseCards(query).total, 52);
  query.sort = "invalid";
  EXPECT_THROW(service.browseCards(query), std::invalid_argument);
  query.sort = "sortField";
  query.page = -1;
  EXPECT_THROW(service.browseCards(query), std::invalid_argument);
  service.deleteCard(ids.front());
  EXPECT_FALSE(repository_->findCardById(ids.front()));
  EXPECT_THROW(service.deleteCard(ids.front()), std::out_of_range);
  EXPECT_EQ(service.getTags(), (std::vector<std::string>{"even", "odd"}));
}

TEST_F(CardRepositoryTest, BulkActionsUseAllMatchingIdsAndPreserveExistingTags) {
  zikron::cards::Card first{1, 1};
  first.setTags({"keep", "selected"});
  ASSERT_TRUE(repository_->saveCard(first)) << repository_->getLastError();
  zikron::cards::Card excluded{1, 1};
  excluded.setTags({"selected"});
  ASSERT_TRUE(repository_->saveCard(excluded)) << repository_->getLastError();
  zikron::cards::Card other{1, 1};
  ASSERT_TRUE(repository_->saveCard(other)) << repository_->getLastError();

  zikron::cards::BrowseQuery query;
  query.tag = "selected";
  const auto ids = repository_->findMatchingCardIds(query, {excluded.getId()});
  ASSERT_EQ(ids, std::vector{first.getId()});
  EXPECT_EQ(repository_->addTagsToCards(ids, {"keep", "new"}), 1);
  EXPECT_EQ(repository_->addTagsToCards(ids, {"keep", "new"}), 0);
  EXPECT_EQ(repository_->findCardById(first.getId())->getTags(), (std::set<std::string>{"keep", "new", "selected"}));
  EXPECT_EQ(repository_->findCardById(excluded.getId())->getTags(), std::set<std::string>{"selected"});

  EXPECT_EQ(repository_->deleteCards(ids), 1);
  EXPECT_FALSE(repository_->findCardById(first.getId()));
  EXPECT_TRUE(repository_->findCardById(excluded.getId()));
  EXPECT_TRUE(repository_->findCardById(other.getId()));
}

TEST_F(CardRepositoryTest, BulkActionsRollBackWhenOneCardNoLongerExists) {
  zikron::cards::Card card{1, 1};
  ASSERT_TRUE(repository_->saveCard(card)) << repository_->getLastError();
  const std::vector ids{card.getId(), zikron::Uuid::generateV4()};
  EXPECT_THROW(repository_->deleteCards(ids), std::out_of_range);
  ASSERT_TRUE(repository_->findCardById(card.getId()));
  EXPECT_THROW(repository_->addTagsToCards(ids, {"new"}), std::out_of_range);
  EXPECT_TRUE(repository_->findCardById(card.getId())->getTags().empty());
}

TEST_F(CardRepositoryTest, BrowseUntaggedMatchesOnlyCardsWithNoTags) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::CardService service{*repository_, types};
  const auto untagged = service.createCard(1, 1, {}, {});
  service.createCard(1, 1, {}, {"Untagged"});
  const auto emptyTag = service.createCard(1, 1, {}, {""});

  zikron::cards::BrowseQuery query;
  query.untagged = true;
  const auto result = service.browseCards(query);
  EXPECT_EQ(result.total, 1);
  ASSERT_EQ(result.items.size(), 1);
  EXPECT_EQ(result.items.front().id, untagged.getId());

  query.tag = "";
  EXPECT_THROW(service.browseCards(query), std::invalid_argument);
  query.untagged = false;
  const auto literalTag = service.browseCards(query);
  EXPECT_EQ(literalTag.total, 1);
  ASSERT_EQ(literalTag.items.size(), 1);
  EXPECT_EQ(literalTag.items.front().id, emptyTag.getId());

  query.tag.reset();
  query.untagged = true;
  service.updateCardContent(untagged.getId(), {}, {"new tag"});
  EXPECT_EQ(service.browseCards(query).total, 0);
}

TEST_F(CardRepositoryTest, TemplateServiceCreatesAndDeletesFields) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  auto type = service.createTemplate("Vocabulary", {});
  const auto id = type.getId();
  type = service.createField(id, "Word");
  const auto first = type.getFieldDefinitions().front().id;
  EXPECT_EQ(type.getSortFieldId(), first);
  type = service.createField(id, "Translation");
  const auto second = type.getFieldDefinitions().back().id;
  ASSERT_EQ(type.getFieldDefinitions().size(), 2);
  EXPECT_NE(first, second);
  EXPECT_EQ(type.getSortFieldId(), first);
  EXPECT_THROW(service.createField(id, "Word"), std::invalid_argument);
  EXPECT_THROW(service.createField(id, " "), std::invalid_argument);

  zikron::cards::Card card{1, id};
  card.setFields({{second, ""}});
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_THROW(service.deleteField(id, second), std::invalid_argument);
  EXPECT_EQ(service.getTemplateById(id).getFieldDefinitions(), type.getFieldDefinitions());
  service.deleteField(id, first);
  const auto updated = service.getTemplateById(id);
  ASSERT_EQ(updated.getFieldDefinitions().size(), 1);
  EXPECT_EQ(updated.getSortFieldId(), second);
  EXPECT_EQ(repository_->findCardById(card.getId())->getFields(), card.getFields());
  EXPECT_THROW(service.deleteField(id, first), std::out_of_range);

  card.setFields({});
  ASSERT_TRUE(repository_->saveCard(card));
  service.deleteField(id, second);
  EXPECT_TRUE(service.getTemplateById(id).getFieldDefinitions().empty());
  EXPECT_FALSE(service.getTemplateById(id).getSortFieldId());
}

TEST_F(CardRepositoryTest, TemplateServiceRenamesAndDeletesUnusedTypes) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  const auto type = service.createTemplate("Original", {"Front", "Back"});
  const auto id = type.getId();
  const auto renamed = service.renameTemplate(id, "Renamed");
  EXPECT_EQ(renamed.getId(), id);
  EXPECT_EQ(renamed.getName(), "Renamed");
  EXPECT_EQ(renamed.getFieldDefinitions(), type.getFieldDefinitions());
  EXPECT_EQ(renamed.getSortFieldId(), type.getSortFieldId());
  EXPECT_THROW(service.renameTemplate(id, " "), std::invalid_argument);

  zikron::cards::Card card{1, id};
  ASSERT_TRUE(repository_->saveCard(card));
  EXPECT_THROW(service.deleteTemplate(id), std::invalid_argument);
  EXPECT_TRUE(types.findTemplateById(id));
  EXPECT_TRUE(repository_->findCardById(card.getId()));
  ASSERT_TRUE(repository_->deleteCard(card.getId()));
  service.deleteTemplate(id);
  EXPECT_FALSE(types.findTemplateById(id));
  EXPECT_EQ(query("SELECT count(*) FROM template_fields"), "2");
  EXPECT_THROW(service.deleteTemplate(id), std::out_of_range);
}

TEST_F(CardRepositoryTest, FrontFieldsPersistIndependentlyOfBrowseAndSorting) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService typeService{types};
  zikron::cards::CardService service{*repository_, types};
  auto type = typeService.createTemplate("Hebrew", {"Hebrew", "Transliteration", "English"});
  const auto id = type.getId();
  const auto front = type.getFieldDefinitions()[0].id;
  const auto extra = type.getFieldDefinitions()[1].id;
  const auto back = type.getFieldDefinitions()[2].id;
  EXPECT_TRUE(type.getFrontFieldIds().empty());
  auto card = service.createCard(1, id, {{front, "Question"}, {extra, "Transliteration"}, {back, "Answer"}}, {});
  const std::vector<zikron::Uuid> selected{front, extra};
  EXPECT_EQ(typeService.setFrontFields(id, selected).getFrontFieldIds(), selected);
  EXPECT_THROW(typeService.setFrontFields(id, {front, front}), std::invalid_argument);
  EXPECT_THROW(typeService.setFrontFields(id, {zikron::Uuid::generateV4()}), std::invalid_argument);
  typeService.renameField(id, extra, "Pronunciation");
  const auto rows = service.browseCards(zikron::cards::BrowseQuery{});
  ASSERT_EQ(rows.total, 1);
  EXPECT_EQ(rows.items.front().answer, "Transliteration · Answer");
  EXPECT_EQ(repository_->findCardById(card.getId())->getSortField(), "Question");
  reopenDatabase();
  zikron::persistence::TemplateRepository reopened{*database_};
  zikron::cards::TemplateService reopenedService{reopened};
  EXPECT_EQ(reopenedService.getTemplateById(id).getFrontFieldIds(), selected);
  EXPECT_TRUE(reopenedService.setFrontFields(id, {}).getFrontFieldIds().empty());
}

TEST_F(CardRepositoryTest, DeletingUnusedFrontFieldRemovesItsSelection) {
  zikron::persistence::TemplateRepository types{*database_};
  zikron::cards::TemplateService service{types};
  auto type = service.createTemplate("Example", {"First", "Second"});
  const auto first = type.getFieldDefinitions()[0].id;
  const auto second = type.getFieldDefinitions()[1].id;
  service.setFrontFields(type.getId(), {first, second});
  service.deleteField(type.getId(), second);
  EXPECT_EQ(service.getTemplateById(type.getId()).getFrontFieldIds(), (std::vector<zikron::Uuid>{first}));
}

}
