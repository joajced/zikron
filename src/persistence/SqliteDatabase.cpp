#include <zikron/persistence/SqliteDatabase.hpp>
#include <sqlite3.h>
#include <zikron/Uuid.hpp>
#include "Schema.hpp"
#include "DeckOptionsConfig.hpp"
#include "BrowseSearch.hpp"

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

void SqliteStatement::bindInt64(const int parameter, const std::int64_t value) {
  checkBinding(sqlite3_bind_int64(statement_.get(), parameter, value));
}

void SqliteStatement::bindNull(const int parameter) {
  checkBinding(sqlite3_bind_null(statement_.get(), parameter));
}

void SqliteStatement::bindDouble(const int parameter, const double value) {
  checkBinding(sqlite3_bind_double(statement_.get(), parameter, value));
}

void SqliteStatement::bindText(const int parameter, const std::string_view value) {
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

bool SqliteStatement::isNull(const int column) const noexcept {
  return sqlite3_column_type(statement_.get(), column) == SQLITE_NULL;
}

double SqliteStatement::columnDouble(const int column) const noexcept {
  return sqlite3_column_double(statement_.get(), column);
}

std::int64_t SqliteStatement::columnInt64(const int column) const noexcept {
  return sqlite3_column_int64(statement_.get(), column);
}

std::string SqliteStatement::columnText(const int column) const {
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
  browse_search::registerFunctions(connection_.get());
  execute("PRAGMA foreign_keys = OFF");
  initializeSchema();
  execute("PRAGMA foreign_keys = ON");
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

void SqliteTransaction::requireActiveFor(const SqliteDatabase& database) const {
  if (!active_ || &database_ != &database || sqlite3_get_autocommit(database_.connection_.get())) {
    throw std::logic_error{"Expected an active transaction on this database"};
  }
}

SqliteTransaction SqliteDatabase::beginTransaction() {
  return SqliteTransaction{*this};
}

void SqliteDatabase::initializeSchema() {
  auto transaction = beginTransaction();
  constexpr std::int64_t schemaVersion = 13;
  const auto verifyAndCommit = [&] {
    auto check = prepare("PRAGMA foreign_key_check");
    if (check.step()) throw std::runtime_error{"Database schema contains invalid foreign keys"};
    transaction.commit();
  };
  std::int64_t version;
  {
    auto statement = prepare("PRAGMA user_version");
    statement.step();
    version = statement.columnInt64(0);
  }
  if (version == schemaVersion) {
    transaction.commit();
    return;
  }
  // Use the current table names for all subsequent data backfills.
  if (version > 0 && version < schemaVersion) {
    const bool usesLegacyNames = prepare(
      "SELECT 1 FROM sqlite_schema WHERE type='table' AND name='card_types'").step();
    if (usesLegacyNames) {
      execute(R"sql(
        ALTER TABLE card_types RENAME TO templates;
        ALTER TABLE card_type_fields RENAME TO template_fields;
        ALTER TABLE template_fields RENAME COLUMN card_type_id TO template_id;
        ALTER TABLE cards RENAME COLUMN card_type_id TO template_id;
        DROP INDEX cards_card_type_id;
        CREATE INDEX cards_template_id ON cards(template_id, date_created, id);
      )sql");
      if (version == 12) {
        execute(R"sql(
          ALTER TABLE card_type_metadata RENAME TO template_metadata;
          ALTER TABLE template_metadata RENAME COLUMN card_type_id TO template_id;
        )sql");
      }
    }
  }
  if (version == 1) {
    execute(R"sql(
      CREATE TABLE review_history (
        id TEXT PRIMARY KEY NOT NULL,
        card_id TEXT NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
        review_date INTEGER NOT NULL,
        grade INTEGER NOT NULL CHECK (grade IN (1, 2, 3, 4))
      );
      CREATE INDEX review_history_card_id ON review_history(card_id, review_date, id);
      PRAGMA user_version = 2;
    )sql");
    version = 2;
  }
  if (version == 2) {
    execute(R"sql(
      CREATE INDEX cards_deck_due_date ON cards(deck_id, due_date, id);
      CREATE INDEX cards_deck_new ON cards(deck_id, date_created, id) WHERE due_date IS NULL;
      PRAGMA user_version = 3;
    )sql");
    version = 3;
  }
  if (version == 3) {
    execute(R"sql(
      ALTER TABLE cards ADD COLUMN review_phase INTEGER NOT NULL DEFAULT 0
        CHECK (review_phase IN (0, 1, 2, 3));
      UPDATE cards SET review_phase=2 WHERE last_review_date IS NOT NULL;
      PRAGMA user_version = 4;
    )sql");
    version = 4;
  }
  if (version == 4) {
    execute(R"sql(
      ALTER TABLE decks ADD COLUMN icon TEXT NOT NULL DEFAULT ''
        CHECK (length(icon) <= 10 AND instr(icon, char(0)) = 0);
      PRAGMA user_version = 5;
    )sql");
    version = 5;
  }
  if (version == 5) {
    execute(R"sql(
      ALTER TABLE templates ADD COLUMN front_field_ids TEXT NOT NULL DEFAULT '[]'
        CHECK (json_valid(front_field_ids) AND json_type(front_field_ids) = 'array');
      PRAGMA user_version = 6;
    )sql");
    version = 6;
  }
  if (version == 6) {
    execute(R"sql(
      ALTER TABLE cards ADD COLUMN merged_review_phase INTEGER NOT NULL DEFAULT 0
        CHECK (merged_review_phase IN (0, 1, 2));
      UPDATE cards SET merged_review_phase=CASE WHEN review_phase=3 THEN 1 ELSE review_phase END;
      ALTER TABLE cards DROP COLUMN review_phase;
      ALTER TABLE cards RENAME COLUMN merged_review_phase TO review_phase;
      PRAGMA user_version = 7;
    )sql");
    version = 7;
  }
  if (version == 7) {
    execute(R"sql(
      CREATE TABLE deck_options_groups (
        id INTEGER PRIMARY KEY,
        config TEXT NOT NULL CHECK (CASE WHEN json_valid(config) THEN json_type(config) = 'object' ELSE 0 END)
      );
    )sql");
    {
      auto groups = prepare("INSERT INTO deck_options_groups (id, config) SELECT id, ?1 FROM decks");
      groups.bindText(1, deckOptionsConfig());
      groups.execute();
    }
    execute(R"sql(
      CREATE TABLE decks_new (
        id INTEGER PRIMARY KEY,
        name TEXT NOT NULL,
        date_created INTEGER NOT NULL,
        date_modified INTEGER NOT NULL,
        icon TEXT NOT NULL DEFAULT '' CHECK (length(icon) <= 10 AND instr(icon, char(0)) = 0),
        deck_options_group_id INTEGER NOT NULL REFERENCES deck_options_groups(id)
      );
      INSERT INTO decks_new SELECT id, name, date_created, date_modified, icon, id FROM decks;
      DROP TABLE decks;
      ALTER TABLE decks_new RENAME TO decks;
      CREATE UNIQUE INDEX decks_options_group ON decks(deck_options_group_id);
      ALTER TABLE review_history ADD COLUMN previous_phase INTEGER CHECK (previous_phase IN (0, 1, 2));
      CREATE INDEX review_history_review_date ON review_history(review_date);
      PRAGMA user_version = 8;
    )sql");
    version = 8;
  }
  if (version == 8) {
    execute(R"sql(
      ALTER TABLE cards ADD COLUMN learning_step INTEGER
        CHECK (learning_step IS NULL OR (typeof(learning_step) = 'integer' AND learning_step BETWEEN 0 AND 2147483647));
      UPDATE cards SET learning_step=1 WHERE review_phase=1;
      PRAGMA user_version = 9;
    )sql");
    version = 9;
  }
  if (version == 9) {
    execute(R"sql(
      ALTER TABLE review_history ADD COLUMN completed_phase INTEGER CHECK (completed_phase IN (0, 2));
      WITH known_completions AS (
        SELECT h.id,
          CASE h.previous_phase
            WHEN 0 THEN 0
            WHEN 2 THEN 2
            WHEN 1 THEN (
              SELECT CASE WHEN p.previous_phase=0
                AND date(p.review_date, 'unixepoch', 'localtime')=date(h.review_date, 'unixepoch', 'localtime')
                THEN 0 ELSE 2 END
              FROM review_history p WHERE p.card_id=h.card_id
                AND p.review_date<h.review_date AND p.previous_phase IN (0, 2)
              ORDER BY p.review_date DESC, p.id DESC LIMIT 1
            )
          END AS phase
        FROM cards c JOIN review_history h ON h.card_id=c.id AND h.review_date=c.last_review_date
        WHERE c.review_phase=2 AND h.grade<>1 AND h.previous_phase IS NOT NULL
          AND date(c.due_date, 'unixepoch', 'localtime')>date(c.last_review_date, 'unixepoch', 'localtime')
          AND (SELECT count(*) FROM review_history p WHERE p.card_id=h.card_id AND p.review_date=h.review_date)=1
          AND NOT EXISTS (SELECT 1 FROM review_history p WHERE p.card_id=h.card_id AND p.review_date>h.review_date)
      )
      UPDATE review_history SET completed_phase=(SELECT phase FROM known_completions WHERE id=review_history.id)
      WHERE id IN (SELECT id FROM known_completions WHERE phase IS NOT NULL);
      PRAGMA user_version = 10;
    )sql");
    version = 10;
  }
  if (version == 10) {
    execute(R"sql(
      CREATE TABLE IF NOT EXISTS card_browse_text (
        card_id TEXT PRIMARY KEY NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
        answer TEXT NOT NULL,
        search_sort_field TEXT NOT NULL,
        search_answer TEXT NOT NULL
      );
      DELETE FROM card_browse_text WHERE card_id NOT IN (SELECT id FROM cards);
      PRAGMA user_version = 11;
    )sql");
    browse_search::refresh(*this);
    version = 11;
  }
  if (version == 11) {
    execute(R"sql(
      CREATE TABLE IF NOT EXISTS template_metadata (
        template_id INTEGER PRIMARY KEY REFERENCES templates(id) ON DELETE CASCADE,
        built_in_key TEXT UNIQUE,
        revision TEXT NOT NULL DEFAULT ''
      );
    )sql");
    auto builtIn = prepare("SELECT 1 FROM template_metadata WHERE built_in_key='basic'");
    if (!builtIn.step()) {
      // Only adopt the original starter layout. Preserve edited types as custom types.
      auto adopted = prepare(R"sql(
        INSERT INTO template_metadata (template_id, built_in_key)
        SELECT t.id, 'basic' FROM templates t
        JOIN template_fields f ON f.template_id=t.id AND f.position=0 AND f.name='Front'
        JOIN template_fields b ON b.template_id=t.id AND b.position=1 AND b.name='Back'
        WHERE t.id=1 AND t.name='Basic' AND t.sort_field_id=f.id
          AND t.front_field_ids IN ('[]', json_array(f.id))
          AND (SELECT COUNT(*) FROM template_fields WHERE template_id=t.id)=2
        ON CONFLICT(template_id) DO UPDATE SET built_in_key=excluded.built_in_key
      )sql");
      adopted.execute();
      if (!changedRows()) {
        auto starter = prepare("INSERT INTO templates (name) VALUES ('Basic')");
        starter.execute();
        seedBasicTemplate(lastInsertId());
      }
    }
    version = 12;
  }
  if (version == 12) {
    execute("PRAGMA user_version = 13");
    verifyAndCommit();
    return;
  }
  auto existing = prepare("SELECT 1 FROM sqlite_master WHERE name NOT LIKE 'sqlite_%' LIMIT 1");
  if (version != 0 || existing.step()) {
    throw std::runtime_error{"Incompatible database schema; expected version 13"};
  }
  execute(schemaSql);
  {
    auto group = prepare("INSERT INTO deck_options_groups (id, config) VALUES (1, ?1)");
    group.bindText(1, deckOptionsConfig());
    group.execute();
  }
  execute(R"sql(
    INSERT INTO decks (id, name, date_created, date_modified, deck_options_group_id)
    VALUES (1, 'Default', CAST(strftime('%s', 'now') AS INTEGER), CAST(strftime('%s', 'now') AS INTEGER), 1);
    INSERT INTO templates (id, name) VALUES (1, 'Basic');
  )sql");
  seedBasicTemplate(1);
  verifyAndCommit();
}

void SqliteDatabase::seedBasicTemplate(std::int64_t typeId) {
  std::optional<Uuid> frontId;
  std::int64_t position = 0;
  for (const auto name : {"Front", "Back"}) {
    const auto id = Uuid::generateV4();
    if (!frontId) frontId = id;
    auto field = prepare(
      "INSERT INTO template_fields (id, template_id, name, position) VALUES (?1, ?2, ?3, ?4)");
    field.bindText(1, id.toString());
    field.bindInt64(2, typeId);
    field.bindText(3, name);
    field.bindInt64(4, position++);
    field.execute();
  }
  auto selectFront = prepare("UPDATE templates SET sort_field_id=?1 WHERE id=?2");
  selectFront.bindText(1, frontId->toString());
  selectFront.bindInt64(2, typeId);
  selectFront.execute();
  auto mark = prepare("INSERT INTO template_metadata (template_id, built_in_key) VALUES (?1, 'basic')");
  mark.bindInt64(1, typeId);
  mark.execute();
}
void SqliteDatabase::execute(const char* sql) {
  if (sqlite3_exec(connection_.get(), sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
    throwSqliteError(connection_.get());
  }
}

}
