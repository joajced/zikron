#include <zikron/storage/CardRepository.hpp>
#include <sqlite3.h>

namespace zikron::storage {

CardRepository::CardRepository(const std::filesystem::path& databasePath) {
  try {
    createDatabase(databasePath);
    execute("PRAGMA foreign_keys = ON");
    execute("BEGIN");
    createDecksTable();
    createCardsTable();
    execute("COMMIT");
  } catch (...) {
    if (database_) {
      sqlite3_close(database_);
      database_ = nullptr;
    }
    throw;
  }
}

CardRepository::~CardRepository() {
  sqlite3_close(database_);
}

void CardRepository::createDatabase(const std::filesystem::path& databasePath) {
  if (databasePath.empty()) {
    throw std::invalid_argument{"Database path must not be empty"};
  }
  if (databasePath.has_parent_path()) {
    std::filesystem::create_directories(databasePath.parent_path());
  }
  const auto path = databasePath.string();
  if (sqlite3_open_v2(path.c_str(), &database_,
      SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
    throw std::runtime_error{std::string{"Cannot open database: "} + sqlite3_errmsg(database_)};
  }
  if (sqlite3_busy_timeout(database_, 5'000) != SQLITE_OK) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }
}

void CardRepository::execute(const char* sql) {
  if (sqlite3_exec(database_, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }
}

void CardRepository::createDecksTable() {
  execute(R"sql(
    CREATE TABLE IF NOT EXISTS decks (
      id INTEGER PRIMARY KEY,
      name TEXT NOT NULL,
      date_created INTEGER NOT NULL,
      date_modified INTEGER NOT NULL
    );
    INSERT INTO decks (id, name, date_created, date_modified)
    VALUES (1, 'Default', CAST(strftime('%s', 'now') AS INTEGER),
                         CAST(strftime('%s', 'now') AS INTEGER))
    ON CONFLICT(id) DO NOTHING;
  )sql");
}

void CardRepository::createCardsTable() {
  execute(R"sql(
    CREATE TABLE IF NOT EXISTS cards (
      id TEXT PRIMARY KEY NOT NULL,
      deck_id INTEGER NOT NULL REFERENCES decks(id),
      date_created INTEGER NOT NULL,
      date_modified INTEGER NOT NULL,
      state INTEGER NOT NULL CHECK (state BETWEEN 0 AND 3),
      new_position INTEGER,
      remaining_steps INTEGER,
      scheduled_secs INTEGER,
      elapsed_secs INTEGER,
      scheduled_days INTEGER,
      elapsed_days INTEGER,
      lapses INTEGER,
      learning_stability REAL,
      learning_difficulty REAL,
      review_stability REAL,
      review_difficulty REAL
    );
    CREATE INDEX IF NOT EXISTS cards_deck_id ON cards(deck_id);
  )sql");
}

bool CardRepository::saveCard(const zikron::cards::Card& card) {
  lastError_.clear();
  constexpr auto sql = R"sql(
    INSERT INTO cards (
      id, deck_id, date_created, date_modified, state, new_position,
      remaining_steps, scheduled_secs, elapsed_secs,
      scheduled_days, elapsed_days, lapses,
      learning_stability, learning_difficulty, review_stability, review_difficulty
    ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16)
    ON CONFLICT(id) DO UPDATE SET
      deck_id = excluded.deck_id,
      date_modified = excluded.date_modified,
      state = excluded.state,
      new_position = excluded.new_position,
      remaining_steps = excluded.remaining_steps,
      scheduled_secs = excluded.scheduled_secs,
      elapsed_secs = excluded.elapsed_secs,
      scheduled_days = excluded.scheduled_days,
      elapsed_days = excluded.elapsed_days,
      lapses = excluded.lapses,
      learning_stability = excluded.learning_stability,
      learning_difficulty = excluded.learning_difficulty,
      review_stability = excluded.review_stability,
      review_difficulty = excluded.review_difficulty
  )sql";

  sqlite3_stmt* rawStatement{nullptr};
  const auto prepareResult = sqlite3_prepare_v2(database_, sql, -1, &rawStatement, nullptr);
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement{
    rawStatement, sqlite3_finalize
  };
  if (prepareResult != SQLITE_OK) {
    lastError_ = sqlite3_errmsg(database_);
    return false;
  }

  int bindResult{SQLITE_OK};
  const auto bind = [&](int result) {
    if (bindResult == SQLITE_OK) {
      bindResult = result;
    }
  };
  const auto id = card.getId().toString();
  bind(sqlite3_bind_text(rawStatement, 1, id.c_str(), -1, SQLITE_TRANSIENT));
  bind(sqlite3_bind_int(rawStatement, 2, card.getDeckId()));
  bind(sqlite3_bind_int64(rawStatement, 3, card.getDateCreated().time_since_epoch().count()));
  bind(sqlite3_bind_int64(rawStatement, 4, card.getDateModified().time_since_epoch().count()));

  const auto bindMemory = [&](int index, const std::optional<scheduling::FsrsMemoryState>& memory) {
    if (memory) {
      if (!std::isfinite(memory->stability_) || !std::isfinite(memory->difficulty_)) {
        lastError_ = "Memory state must contain finite numbers";
        return;
      }
      bind(sqlite3_bind_double(rawStatement, index, memory->stability_));
      bind(sqlite3_bind_double(rawStatement, index + 1, memory->difficulty_));
    }
  };
  const auto bindLearning = [&](const scheduling::LearnState& state) {
    bind(sqlite3_bind_int64(rawStatement, 7, state.remainingSteps_));
    bind(sqlite3_bind_int64(rawStatement, 8, state.scheduledSecs_));
    bind(sqlite3_bind_int64(rawStatement, 9, state.elapsedSecs_));
    bindMemory(13, state.memoryState_);
  };
  const auto bindReview = [&](const scheduling::ReviewState& state) {
    bind(sqlite3_bind_int64(rawStatement, 10, state.scheduledDays_));
    bind(sqlite3_bind_int64(rawStatement, 11, state.elapsedDays_));
    bind(sqlite3_bind_int64(rawStatement, 12, state.lapses_));
    bindMemory(15, state.memoryState_);
  };

  // Explicit storage tags: independent of the variant's alternative ordering.
  // Unbound parameters are NULL, clearing irrelevant fields on state changes.
  std::visit([&](const auto& state) {
    using StateType = std::remove_cvref_t<decltype(state)>;
    if constexpr (std::is_same_v<StateType, scheduling::NewState>) {
      bind(sqlite3_bind_int(rawStatement, 5, 0));
      bind(sqlite3_bind_int64(rawStatement, 6, state.position_));
    } else if constexpr (std::is_same_v<StateType, scheduling::LearnState>) {
      bind(sqlite3_bind_int(rawStatement, 5, 1));
      bindLearning(state);
    } else if constexpr (std::is_same_v<StateType, scheduling::ReviewState>) {
      bind(sqlite3_bind_int(rawStatement, 5, 2));
      bindReview(state);
    } else if constexpr (std::is_same_v<StateType, scheduling::RelearnState>) {
      bind(sqlite3_bind_int(rawStatement, 5, 3));
      bindLearning(state.learning_);
      bindReview(state.review_);
    }
  }, card.getSchedulingState().getState());

  if (!lastError_.empty()) {
    return false;
  }
  if (bindResult != SQLITE_OK) {
    lastError_ = sqlite3_errstr(bindResult);
    return false;
  }
  if (sqlite3_step(rawStatement) != SQLITE_DONE) {
    lastError_ = sqlite3_errmsg(database_);
    return false;
  }
  return true;
}

const std::string& CardRepository::getLastError() const noexcept {
  return lastError_;
}

}
