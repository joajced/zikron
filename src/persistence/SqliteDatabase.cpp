#include <zikron/persistence/SqliteDatabase.hpp>
#include <sqlite3.h>
#include <zikron/Uuid.hpp>

namespace zikron::persistence {
namespace {

[[noreturn]] void throwSqliteError(sqlite3* connection) {
  throw SqliteError{sqlite3_extended_errcode(connection), sqlite3_errmsg(connection)};
}

void checkBinding(int result) {
  if (result != SQLITE_OK) {
    throw SqliteError{result, sqlite3_errstr(result)};
  }
}

}

SqliteError::SqliteError(int code, const char* message)
  : std::runtime_error{message}
  , code_{code}
{}

bool SqliteError::isForeignKeyViolation() const noexcept {
  return code_ == SQLITE_CONSTRAINT_FOREIGNKEY;
}

SqliteStatement::SqliteStatement(sqlite3_stmt* statement) noexcept
  : statement_{statement}
{}

void SqliteStatement::StatementDeleter::operator()(sqlite3_stmt* statement) const noexcept {
  sqlite3_finalize(statement);
}

void SqliteStatement::bindInt64(int parameter, std::int64_t value) {
  checkBinding(sqlite3_bind_int64(statement_.get(), parameter, value));
}

void SqliteStatement::bindNull(int parameter) {
  checkBinding(sqlite3_bind_null(statement_.get(), parameter));
}

void SqliteStatement::bindDouble(int parameter, double value) {
  checkBinding(sqlite3_bind_double(statement_.get(), parameter, value));
}

void SqliteStatement::bindText(int parameter, std::string_view value) {
  const auto* text = value.empty() ? "" : value.data();
  checkBinding(sqlite3_bind_text64(statement_.get(), parameter, text, value.size(),
                                   SQLITE_TRANSIENT, SQLITE_UTF8));
}

void SqliteStatement::execute() {
  if (step()) {
    throw std::logic_error{"Statement unexpectedly returned a row"};
  }
}

bool SqliteStatement::step() {
  const auto result = sqlite3_step(statement_.get());
  if (result == SQLITE_ROW) {
    return true;
  }
  if (result == SQLITE_DONE) {
    return false;
  }
  throwSqliteError(sqlite3_db_handle(statement_.get()));
}

bool SqliteStatement::isNull(int column) const noexcept {
  return sqlite3_column_type(statement_.get(), column) == SQLITE_NULL;
}

double SqliteStatement::columnDouble(int column) const noexcept {
  return sqlite3_column_double(statement_.get(), column);
}

std::int64_t SqliteStatement::columnInt64(int column) const noexcept {
  return sqlite3_column_int64(statement_.get(), column);
}

std::string SqliteStatement::columnText(int column) const {
  const auto* text = sqlite3_column_text(statement_.get(), column);
  if (!text) {
    auto* connection = sqlite3_db_handle(statement_.get());
    if (sqlite3_errcode(connection) == SQLITE_NOMEM) {
      throwSqliteError(connection);
    }
    throw std::runtime_error{"Expected a non-NULL text column"};
  }
  const auto size = static_cast<std::size_t>(sqlite3_column_bytes(statement_.get(), column));
  return std::string{reinterpret_cast<const char*>(text), size};
}

SqliteDatabase::SqliteDatabase(const std::filesystem::path& databasePath) {
  if (databasePath.empty()) {
    throw std::invalid_argument{"Database path must not be empty"};
  }
  if (databasePath.has_parent_path()) {
    std::filesystem::create_directories(databasePath.parent_path());
  }

  const auto path = databasePath.string();
  sqlite3* connection{nullptr};
  const auto result = sqlite3_open_v2(path.c_str(), &connection,
    SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
  connection_.reset(connection);
  if (result != SQLITE_OK) {
    throw std::runtime_error{std::string{"Cannot open database: "} + sqlite3_errmsg(connection_.get())};
  }

  if (sqlite3_busy_timeout(connection_.get(), 5'000) != SQLITE_OK) {
    throwSqliteError(connection_.get());
  }
  execute("PRAGMA foreign_keys = ON");
  initializeSchema();
}

void SqliteDatabase::ConnectionDeleter::operator()(sqlite3* connection) const noexcept {
  sqlite3_close_v2(connection);
}

SqliteStatement SqliteDatabase::prepare(const char* sql) {
  sqlite3_stmt* rawStatement{nullptr};
  const auto result = sqlite3_prepare_v2(connection_.get(), sql, -1, &rawStatement, nullptr);
  SqliteStatement statement{rawStatement};
  if (result != SQLITE_OK) {
    throwSqliteError(connection_.get());
  }
  if (!rawStatement) {
    throw std::invalid_argument{"Expected a SQL statement"};
  }
  return statement;
}

std::int64_t SqliteDatabase::lastInsertId() const noexcept {
  return sqlite3_last_insert_rowid(connection_.get());
}

std::int64_t SqliteDatabase::changedRows() const noexcept {
  return sqlite3_changes64(connection_.get());
}

SqliteTransaction::SqliteTransaction(SqliteDatabase& database)
  : database_{database}
  , active_{true}
{
  database_.execute("BEGIN IMMEDIATE");
}

SqliteTransaction::~SqliteTransaction() {
  if (active_) {
    sqlite3_exec(database_.connection_.get(), "ROLLBACK", nullptr, nullptr, nullptr);
  }
}

void SqliteTransaction::commit() {
  if (!active_) {
    throw std::logic_error{"Transaction has already committed"};
  }
  database_.execute("COMMIT");
  active_ = false;
}

SqliteTransaction SqliteDatabase::beginTransaction() {
  return SqliteTransaction{*this};
}

void SqliteDatabase::initializeSchema() {
  auto transaction = beginTransaction();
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
  execute(R"sql(
    CREATE TABLE IF NOT EXISTS card_types (
      id INTEGER PRIMARY KEY,
      name TEXT NOT NULL
    );
    CREATE TABLE IF NOT EXISTS card_type_fields (
      id TEXT PRIMARY KEY NOT NULL,
      card_type_id INTEGER NOT NULL REFERENCES card_types(id),
      name TEXT NOT NULL,
      UNIQUE (card_type_id, name),
      UNIQUE (card_type_id, id)
    );
    CREATE TABLE IF NOT EXISTS cards (
      id TEXT PRIMARY KEY NOT NULL,
      deck_id INTEGER NOT NULL REFERENCES decks(id),
      card_type_id INTEGER NOT NULL REFERENCES card_types(id),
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
      review_difficulty REAL,
      UNIQUE (id, card_type_id)
    );
    CREATE TABLE IF NOT EXISTS card_review_state (
      card_id TEXT PRIMARY KEY NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
      s_long REAL,
      s_short REAL,
      difficulty REAL,
      last_review_date INTEGER,
      due_date INTEGER,
      CHECK ((s_long IS NULL AND s_short IS NULL AND difficulty IS NULL)
          OR (s_long IS NOT NULL AND s_short IS NOT NULL AND difficulty IS NOT NULL))
    );
    CREATE INDEX IF NOT EXISTS cards_deck_id ON cards(deck_id, date_created, id);
    CREATE INDEX IF NOT EXISTS cards_card_type_id ON cards(card_type_id, date_created, id);
    CREATE TABLE IF NOT EXISTS card_field_values (
      card_id TEXT NOT NULL,
      card_type_id INTEGER NOT NULL,
      field_id TEXT NOT NULL,
      value TEXT NOT NULL,
      PRIMARY KEY (card_id, field_id),
      FOREIGN KEY (card_id, card_type_id) REFERENCES cards(id, card_type_id) ON DELETE CASCADE,
      FOREIGN KEY (card_type_id, field_id) REFERENCES card_type_fields(card_type_id, id)
    );
    CREATE INDEX IF NOT EXISTS card_field_values_definition
      ON card_field_values(card_type_id, field_id);
    CREATE TABLE IF NOT EXISTS card_tags (
      card_id TEXT NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
      tag TEXT NOT NULL,
      PRIMARY KEY (card_id, tag)
    );
  )sql");
  auto basic = prepare("SELECT id FROM card_types WHERE id=1");
  if (!basic.step()) {
    execute("INSERT INTO card_types (id, name) VALUES (1, 'Basic')");
    for (const auto name : {"Front", "Back"}) {
      auto field = prepare("INSERT INTO card_type_fields (id, card_type_id, name) VALUES (?1, 1, ?2)");
      field.bindText(1, Uuid::generateV4().toString());
      field.bindText(2, name);
      field.execute();
    }
  }
  transaction.commit();
}

void SqliteDatabase::execute(const char* sql) {
  if (sqlite3_exec(connection_.get(), sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
    throwSqliteError(connection_.get());
  }
}

}
