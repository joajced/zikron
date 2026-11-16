#include <zikron/storage/DeckRepository.hpp>
#include <sqlite3.h>

namespace zikron::storage {

DeckRepository::DeckRepository(const std::filesystem::path& databasePath) {
  try {
    createDatabase(databasePath);
    createDecksTable();
  } catch (...) {
    if (database_) {
      sqlite3_close(database_);
      database_ = nullptr;
    }
    throw;
  }
}

DeckRepository::~DeckRepository() {
  sqlite3_close(database_);
}

bool DeckRepository::saveDeck(zikron::decks::Deck& deck) {
  lastError_.clear();
  const bool inserting = deck.getId() == 0;
  const auto sql = inserting
    ? "INSERT INTO decks (name, date_created, date_modified) VALUES (?1, ?2, ?3)"
    : "UPDATE decks SET name=?1, date_modified=?3 WHERE id=?4";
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
  bind(sqlite3_bind_text64(rawStatement, 1, deck.getName().data(),
                         deck.getName().size(), SQLITE_TRANSIENT, SQLITE_UTF8));
  if (inserting) {
    bind(sqlite3_bind_int64(rawStatement, 2, deck.getDateCreated().time_since_epoch().count()));
  } else {
    bind(sqlite3_bind_int64(rawStatement, 4, deck.getId()));
  }
  bind(sqlite3_bind_int64(rawStatement, 3, deck.getDateModified().time_since_epoch().count()));
  if (bindResult != SQLITE_OK) {
    lastError_ = sqlite3_errstr(bindResult);
    return false;
  }
  if (sqlite3_step(rawStatement) != SQLITE_DONE) {
    lastError_ = sqlite3_errmsg(database_);
    return false;
  }
  if (inserting) {
    deck.id_ = sqlite3_last_insert_rowid(database_);
  } else if (sqlite3_changes(database_) == 0) {
    lastError_ = "Deck does not exist in this database";
    return false;
  }
  return true;
}

std::optional<zikron::decks::Deck> DeckRepository::findDeckById(std::int64_t id) {
  constexpr auto sql = R"sql(
    SELECT id, name, date_created, date_modified FROM decks WHERE id = ?1
  )sql";
  sqlite3_stmt* rawStatement{nullptr};
  const auto prepareResult = sqlite3_prepare_v2(database_, sql, -1, &rawStatement, nullptr);
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement{
    rawStatement, sqlite3_finalize
  };
  if (prepareResult != SQLITE_OK) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }
  if (sqlite3_bind_int64(statement.get(), 1, id) != SQLITE_OK) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }

  const auto result = sqlite3_step(statement.get());
  if (result == SQLITE_DONE) {
    return std::nullopt;
  }
  if (result != SQLITE_ROW) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }

  const auto* name = sqlite3_column_text(statement.get(), 1);
  if (!name) {
    throw std::runtime_error{"Could not read deck name"};
  }
  const auto nameSize = static_cast<std::size_t>(sqlite3_column_bytes(statement.get(), 1));
  decks::Deck deck{std::string{reinterpret_cast<const char*>(name), nameSize}};
  deck.id_ = sqlite3_column_int64(statement.get(), 0);
  deck.dateCreated_ = decks::TimestampSecs{std::chrono::seconds{sqlite3_column_int64(statement.get(), 2)}};
  deck.dateModified_ = decks::TimestampSecs{std::chrono::seconds{sqlite3_column_int64(statement.get(), 3)}};
  return deck;
}

const std::string& DeckRepository::getLastError() const noexcept {
  return lastError_;
}

void DeckRepository::createDatabase(const std::filesystem::path& databasePath) {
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
  if (sqlite3_busy_timeout(database_, 5'000) != SQLITE_OK
    || sqlite3_exec(database_, "PRAGMA foreign_keys = ON", nullptr, nullptr, nullptr) != SQLITE_OK) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }
}

void DeckRepository::createDecksTable() {
  constexpr auto sql = R"sql(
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
  )sql";
  if (sqlite3_exec(database_, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
    throw std::runtime_error{sqlite3_errmsg(database_)};
  }
}

}
