#include <gtest/gtest.h>
#include <sqlite3.h>

#include <zikron/storage/CardRepository.hpp>
#include <zikron/storage/SqliteDatabase.hpp>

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
    database_ = std::make_unique<zikron::storage::SqliteDatabase>(path_);
    repository_ = std::make_unique<zikron::storage::CardRepository>(*database_);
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
  std::unique_ptr<zikron::storage::CardRepository> repository_;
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

  EXPECT_THROW(zikron::storage::SqliteDatabase{path_}, std::runtime_error);
  EXPECT_EQ(query("SELECT count(*) FROM sqlite_master WHERE type='table' AND name='decks'"), "0");
}

TEST_F(CardRepositoryTest, SavePersistsIdentityAndUpdatesWithoutDuplicates) {
  zikron::cards::Card card{1};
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
  zikron::cards::Card card{1};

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
  zikron::cards::Card card{1};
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
  zikron::cards::Card card{1};
  card.setSchedulingState(zikron::scheduling::LearnState{
    .memoryState_=zikron::scheduling::FsrsMemoryState{
      std::numeric_limits<float>::quiet_NaN(), 5.0f}
  });
  EXPECT_FALSE(repository_->saveCard(card));
  EXPECT_FALSE(repository_->getLastError().empty());
  EXPECT_EQ(query("SELECT count(*) FROM cards"), "0");
}

TEST_F(CardRepositoryTest, DatabaseOpenErrorsAreReported) {
  EXPECT_THROW(zikron::storage::SqliteDatabase{directory_}, std::runtime_error);
}

}
