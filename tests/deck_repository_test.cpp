#include <gtest/gtest.h>
#include <sqlite3.h>

#include <zikron/decks/DeckService.hpp>
#include <zikron/storage/CardRepository.hpp>
#include <zikron/storage/SqliteDatabase.hpp>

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
    database_ = std::make_unique<zikron::storage::SqliteDatabase>(path_);
    repository_ = std::make_unique<zikron::storage::DeckRepository>(*database_);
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
  std::unique_ptr<zikron::storage::SqliteDatabase> database_;
  std::unique_ptr<zikron::storage::DeckRepository> repository_;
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
    "INSERT INTO decks VALUES (2147483648, 'Large ID', 0, 0)",
    nullptr, nullptr, nullptr), SQLITE_OK);
  zikron::decks::DeckService service{*repository_};
  const auto deck = service.createDeck("Vocabulary");
  EXPECT_GT(deck.getId(), std::numeric_limits<int>::max());
  zikron::storage::CardRepository cards{*database_};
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

}
