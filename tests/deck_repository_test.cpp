#include <gtest/gtest.h>
#include <sqlite3.h>

#include <zikron/decks/DeckService.hpp>
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace {

class DeckRepositoryTest : public ::testing::Test {
protected:
  void SetUp() override {
    directory_ = std::filesystem::temp_directory_path()
      / ("zikron-decks-" + zikron::Uuid::generateV4().toString());
    path_ = directory_ / "zikron.sqlite3";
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
    repository_ = std::make_unique<zikron::persistence::DeckRepository>(*database_);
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
  std::unique_ptr<zikron::persistence::DeckRepository> repository_;
  sqlite3* inspection_{nullptr};
};

TEST_F(DeckRepositoryTest, AssignsIdsAndUpdatesWithoutDuplicates) {
  zikron::decks::Deck first{"French"};
  zikron::decks::Deck second{"Japanese"};
  EXPECT_EQ(first.getId(), 0);
  ASSERT_TRUE(repository_->saveDeck(first)) << repository_->getLastError();
  ASSERT_TRUE(repository_->saveDeck(second));
  EXPECT_GT(first.getId(), 1);
  EXPECT_NE(first.getId(), second.getId());
  const auto id = first.getId();
  const auto created = first.getDateCreated();
  first.setName("French's vocabulary");
  first.setDateModified(zikron::decks::TimestampSecs{std::chrono::seconds{123}});
  ASSERT_TRUE(repository_->saveDeck(first));
  EXPECT_EQ(first.getId(), id);
  reopenDatabase();
  EXPECT_EQ(query("SELECT count(*) FROM decks"), "3");
  EXPECT_EQ(query("SELECT name FROM decks WHERE id=2"), "French's vocabulary");
  EXPECT_EQ(query("SELECT date_modified FROM decks WHERE id=2"), "123");
  EXPECT_EQ(query("SELECT date_created FROM decks WHERE id=2"),
            std::to_string(created.time_since_epoch().count()));

  const auto loaded = repository_->findDeckById(id);
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->getId(), id);
  EXPECT_EQ(loaded->getName(), "French's vocabulary");
  EXPECT_EQ(loaded->getDateCreated(), created);
  EXPECT_EQ(loaded->getDateModified(), first.getDateModified());
  EXPECT_FALSE(repository_->findDeckById(-1).has_value());
}

TEST_F(DeckRepositoryTest, ServiceCreatesDecksThatCardsCanReferenceWith64BitIds) {
  ASSERT_EQ(sqlite3_exec(inspection_,
    "INSERT INTO deck_options_groups (id, config) SELECT 2147483648, config FROM deck_options_groups WHERE id=1; INSERT INTO decks (id, name, date_created, date_modified, deck_options_group_id) VALUES (2147483648, 'Large ID', 0, 0, 2147483648)",
    nullptr, nullptr, nullptr), SQLITE_OK);
  zikron::decks::DeckService service{*repository_};
  const auto deck = service.createDeck("Vocabulary");
  EXPECT_GT(deck.getId(), std::numeric_limits<int>::max());
  zikron::persistence::CardRepository cards{*database_};
  zikron::cards::Card card{deck.getId(), 1};
  ASSERT_TRUE(cards.saveCard(card)) << cards.getLastError();
  EXPECT_EQ(query("SELECT deck_id FROM cards"), std::to_string(deck.getId()));
  EXPECT_THROW(service.createDeck(" \t\n"), std::invalid_argument);
  EXPECT_EQ(query("SELECT count(*) FROM decks"), "3");
}

TEST_F(DeckRepositoryTest, FailedSavesPreserveIdentityAndReportErrors) {
  zikron::decks::Deck deck{"French"};
  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_deck BEFORE INSERT ON decks BEGIN SELECT RAISE(ABORT, 'Rejected'); END",
    nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_FALSE(repository_->saveDeck(deck));
  EXPECT_EQ(query("SELECT count(*) FROM deck_options_groups"), "1");
  EXPECT_EQ(deck.getId(), 0);
  EXPECT_FALSE(repository_->getLastError().empty());
  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_deck", nullptr, nullptr, nullptr), SQLITE_OK);
  ASSERT_TRUE(repository_->saveDeck(deck));
  EXPECT_TRUE(repository_->getLastError().empty());
  ASSERT_EQ(sqlite3_exec(inspection_, "DELETE FROM decks WHERE id=2", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_FALSE(repository_->saveDeck(deck));
  EXPECT_FALSE(repository_->getLastError().empty());
  EXPECT_EQ(query("SELECT count(*) FROM decks"), "1");
}

TEST_F(DeckRepositoryTest, OptionsBelongToEachDeckAndSurviveRenameAndReopening) {
  zikron::decks::DeckService service{*repository_};
  auto deck = service.createDeck("Hebrew");
  auto other = service.createDeck("Turkish");
  EXPECT_NE(deck.getDeckOptionsGroupId(), other.getDeckOptionsGroupId());
  const auto original = service.getDeckOptions(deck.getId());
  EXPECT_EQ(original.id, deck.getDeckOptionsGroupId());
  EXPECT_EQ(original.name, "Hebrew");
  EXPECT_EQ(original.newCardsPerDay, 20);
  EXPECT_EQ(original.maximumReviewsPerDay, 200);
  const auto edited = service.editDeckOptions(deck.getId(), 0, std::nullopt);
  EXPECT_EQ(edited.newCardsPerDay, 0);
  EXPECT_EQ(edited.maximumReviewsPerDay, 200);
  EXPECT_THROW(service.editDeckOptions(deck.getId(), -1, 20), std::invalid_argument);
  EXPECT_EQ(service.getDeckOptions(other.getId()).newCardsPerDay, 20);
  service.editDeck(deck.getId(), "Modern Hebrew");
  reopenDatabase();
  zikron::decks::DeckService reopened{*repository_};
  EXPECT_EQ(reopened.getDeckOptions(deck.getId()).name, "Modern Hebrew");
  EXPECT_EQ(reopened.getDeckOptions(deck.getId()).newCardsPerDay, 0);
  EXPECT_EQ(reopened.getDeckOptions(deck.getId()).id, original.id);
  reopened.deleteDeck(deck.getId());
  EXPECT_THROW(reopened.getDeckOptions(deck.getId()), std::out_of_range);
  EXPECT_EQ(query("SELECT count(*) FROM deck_options_groups"), "2");
}

TEST_F(DeckRepositoryTest, ListsDecksWithStableIdsNamesAndTimestamps) {
  zikron::decks::Deck first{"Deutsch"};
  zikron::decks::Deck second{"Türkçe"};
  ASSERT_TRUE(repository_->saveDeck(first));
  ASSERT_TRUE(repository_->saveDeck(second));
  reopenDatabase();
  const auto decks = repository_->findAllDecks();
  ASSERT_EQ(decks.size(), 3);
  EXPECT_EQ(decks[0].getId(), 1);
  EXPECT_EQ(decks[1].getId(), first.getId());
  EXPECT_EQ(decks[1].getName(), first.getName());
  EXPECT_EQ(decks[1].getDateCreated(), first.getDateCreated());
  EXPECT_EQ(decks[1].getDateModified(), first.getDateModified());
  EXPECT_EQ(decks[2].getId(), second.getId());
  EXPECT_EQ(decks[2].getName(), second.getName());
  zikron::decks::DeckService service{*repository_};
  EXPECT_EQ(service.getAllDecks().size(), decks.size());
}

TEST_F(DeckRepositoryTest, HidesOnlyTheEmptyDefaultDeckWhenRequested) {
  zikron::decks::DeckService decks{*repository_};
  zikron::persistence::CardRepository cards{*database_};

  ASSERT_EQ(decks.getAllDecks(false).size(), 1);
  EXPECT_EQ(decks.getAllDecks(false).front().getId(), 1);
  const auto other = decks.createDeck("Vocabulary");
  ASSERT_EQ(decks.getAllDecks().size(), 2);
  ASSERT_EQ(decks.getAllDecks(false).size(), 1);
  EXPECT_EQ(decks.getAllDecks(false).front().getId(), other.getId());

  zikron::cards::Card card{1, 1};
  card.setDueDate(TimestampSecs{std::chrono::seconds{4102444800LL}});
  ASSERT_TRUE(cards.saveCard(card));
  EXPECT_EQ(decks.getAllDecks(false).size(), 2);
  ASSERT_TRUE(cards.deleteCard(card.getId()));
  ASSERT_EQ(decks.getAllDecks(false).size(), 1);
  EXPECT_EQ(decks.getAllDecks(false).front().getId(), other.getId());

  decks.editDeck(1, "Renamed");
  EXPECT_EQ(decks.getAllDecks(false).size(), 2);
  decks.editDeck(1, "Default");
  decks.deleteDeck(other.getId());
  ASSERT_EQ(decks.getAllDecks(false).size(), 1);
  EXPECT_EQ(decks.getAllDecks(false).front().getId(), 1);
}

TEST_F(DeckRepositoryTest, ServiceEditsWithoutChangingIdentityOrCards) {
  zikron::decks::DeckService service{*repository_};
  const auto deck = service.createDeck("Original");
  const auto created = deck.getDateCreated();
  zikron::persistence::CardRepository cards{*database_};
  zikron::cards::Card card{deck.getId(), 1};
  ASSERT_TRUE(cards.saveCard(card));
  const auto renamed = service.editDeck(deck.getId(), "French's vocabulary");
  EXPECT_EQ(renamed.getId(), deck.getId());
  EXPECT_EQ(renamed.getDateCreated(), created);
  EXPECT_EQ(repository_->findDeckById(deck.getId())->getName(), "French's vocabulary");
  EXPECT_TRUE(cards.findCardById(card.getId()));
  EXPECT_THROW(service.editDeck(deck.getId(), " \t\n"), std::invalid_argument);
  EXPECT_THROW(service.editDeck(999, "Missing"), std::out_of_range);
  EXPECT_THROW(service.editDeck(0, "Invalid"), std::invalid_argument);
  EXPECT_EQ(repository_->findDeckById(deck.getId())->getName(), "French's vocabulary");
}

TEST_F(DeckRepositoryTest, PersistsIconsAndSupportsPartialEdits) {
  zikron::decks::DeckService service{*repository_};
  auto deck = service.createDeck("Language", "🇩🇪");
  const auto id = deck.getId();
  const auto created = deck.getDateCreated();
  EXPECT_EQ(deck.getIcon(), "🇩🇪");
  auto edited = service.editDeck(id, "German");
  EXPECT_EQ(edited.getIcon(), "🇩🇪");
  edited = service.editDeck(id, std::nullopt, "👩🏽‍💻");
  EXPECT_EQ(edited.getName(), "German");
  EXPECT_EQ(edited.getIcon(), "👩🏽‍💻");
  reopenDatabase();
  {
    zikron::decks::DeckService reopened{*repository_};
    const auto saved = reopened.getDeckById(id);
    EXPECT_EQ(saved.getIcon(), "👩🏽‍💻");
    EXPECT_EQ(saved.getDateCreated(), created);
    EXPECT_EQ(reopened.getAllDecks().back().getIcon(), "👩🏽‍💻");
    EXPECT_THROW(reopened.editDeck(id, "Invalid change", "word"), std::invalid_argument);
    EXPECT_EQ(reopened.getDeckById(id).getName(), "German");
    EXPECT_EQ(reopened.getDeckById(id).getIcon(), "👩🏽‍💻");
    EXPECT_THROW(reopened.editDeck(id, std::nullopt, std::nullopt), std::invalid_argument);
    EXPECT_EQ(reopened.editDeck(id, std::nullopt, "").getIcon(), "");
  }
  reopenDatabase();
  EXPECT_TRUE(repository_->findDeckById(id)->getIcon().empty());
}

TEST_F(DeckRepositoryTest, ValidatesOneVisibleGraphemeWithAtMostTenCodePoints) {
  zikron::decks::DeckService service{*repository_};
  const std::string longest = "🧑🏻‍❤️‍💋‍🧑🏼";
  const std::vector<std::string> accepted{
    "", "📚", "🇩🇪", "🇹🇷", "🇮🇱", "👍🏽", "👨‍👩‍👧‍👦", "❤️", "❤", "1️⃣", longest, "A", "A\u0301"
  };
  for (const auto& icon : accepted) {
    const auto deck = service.createDeck("Icon", icon);
    EXPECT_EQ(repository_->findDeckById(deck.getId())->getIcon(), icon);
  }
  const std::vector<std::string> rejected{
    "text", "😀😀", "😀 text", " 😀", "😀 ", " ", "\u00A0", "\u200B", "\u0301", "\r\n",
    longest + "\uFE0F", "\xC0\xAF", std::string{"😀\0", 5}, "\xED\xA0\x80"
  };
  for (const auto& icon : rejected) {
    EXPECT_THROW(service.createDeck("Invalid", icon), std::invalid_argument);
  }
  EXPECT_EQ(query("SELECT count(*) FROM decks"), std::to_string(accepted.size() + 1));
  EXPECT_NE(sqlite3_exec(inspection_, "UPDATE decks SET icon='abcdefghijk' WHERE id=1", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_NE(sqlite3_exec(inspection_, "UPDATE decks SET icon=char(0) WHERE id=1", nullptr, nullptr, nullptr), SQLITE_OK);
}

TEST_F(DeckRepositoryTest, UpgradingVersionFourPreservesExistingDecksAndCards) {
  zikron::decks::Deck deck{"Vocabulary"};
  ASSERT_TRUE(repository_->saveDeck(deck));
  zikron::cards::Card card{deck.getId(), 1};
  {
    zikron::persistence::CardRepository cards{*database_};
    ASSERT_TRUE(cards.saveCard(card));
  }
  database_->prepare("ALTER TABLE review_history DROP COLUMN completed_phase").execute();
  database_->prepare("ALTER TABLE cards DROP COLUMN learning_step").execute();
  database_->prepare("DROP INDEX decks_options_group").execute();
  database_->prepare("ALTER TABLE decks DROP COLUMN deck_options_group_id").execute();
  database_->prepare("DROP TABLE deck_options_groups").execute();
  database_->prepare("DROP INDEX review_history_review_date").execute();
  database_->prepare("ALTER TABLE review_history DROP COLUMN previous_phase").execute();
  database_->prepare("ALTER TABLE decks DROP COLUMN icon").execute();
  database_->prepare("ALTER TABLE templates DROP COLUMN front_field_ids").execute();
  database_->prepare("PRAGMA user_version=4").execute();
  reopenDatabase();
  EXPECT_EQ(query("PRAGMA user_version"), "13");
  const auto loaded = repository_->findDeckById(deck.getId());
  ASSERT_TRUE(loaded);
  EXPECT_EQ(loaded->getName(), deck.getName());
  EXPECT_EQ(loaded->getDateCreated(), deck.getDateCreated());
  EXPECT_EQ(loaded->getDateModified(), deck.getDateModified());
  EXPECT_TRUE(loaded->getIcon().empty());
  zikron::persistence::CardRepository cards{*database_};
  EXPECT_TRUE(cards.findCardById(card.getId()));
}

TEST_F(DeckRepositoryTest, DeletingDeckRemovesOnlyItsCardsAtomically) {
  zikron::decks::DeckService service{*repository_};
  const auto deck = service.createDeck("To delete");
  zikron::persistence::CardRepository cards{*database_};
  zikron::cards::Card first{deck.getId(), 1}, second{deck.getId(), 1}, unrelated{1, 1};
  ASSERT_TRUE(cards.saveCard(first));
  ASSERT_TRUE(cards.saveCard(second));
  ASSERT_TRUE(cards.saveCard(unrelated));

  ASSERT_EQ(sqlite3_exec(inspection_,
    "CREATE TRIGGER reject_deck_delete BEFORE DELETE ON decks "
    "BEGIN SELECT RAISE(ABORT, 'Rejected'); END", nullptr, nullptr, nullptr), SQLITE_OK);
  EXPECT_THROW(service.deleteDeck(deck.getId()), std::runtime_error);
  EXPECT_TRUE(repository_->findDeckById(deck.getId()));
  EXPECT_TRUE(cards.findCardById(first.getId()));
  EXPECT_TRUE(cards.findCardById(second.getId()));

  ASSERT_EQ(sqlite3_exec(inspection_, "DROP TRIGGER reject_deck_delete", nullptr, nullptr, nullptr), SQLITE_OK);
  service.deleteDeck(deck.getId());
  EXPECT_FALSE(repository_->findDeckById(deck.getId()));
  EXPECT_TRUE(cards.findCardsByDeckId(deck.getId()).empty());
  EXPECT_FALSE(cards.findCardById(first.getId()));
  EXPECT_FALSE(cards.findCardById(second.getId()));
  EXPECT_TRUE(cards.findCardById(unrelated.getId()));
  EXPECT_THROW(service.deleteDeck(deck.getId()), std::out_of_range);
  EXPECT_THROW(service.deleteDeck(0), std::invalid_argument);
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "1");
}

}
