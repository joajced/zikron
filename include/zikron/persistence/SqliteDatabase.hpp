#pragma once

import std;

struct sqlite3;
struct sqlite3_stmt;

namespace zikron::persistence {

class SqliteError : public std::runtime_error {
public:
  SqliteError(int code, const char* message);
  bool isForeignKeyViolation() const noexcept;

private:
  int code_;
};

class SqliteStatement {
public:
  SqliteStatement(SqliteStatement&&) noexcept = default;
  SqliteStatement& operator=(SqliteStatement&&) noexcept = default;

  // SQL parameter positions start at 1.
  void bindInt64(int parameter, std::int64_t value);
  void bindNull(int parameter);
  void bindDouble(int parameter, double value);
  void bindText(int parameter, std::string_view value);

  void execute();
  // True means a row is available. False means the query is complete.
  bool step();

  bool isNull(int column) const noexcept;
  double columnDouble(int column) const noexcept;

  // Read the current row after a successful step. Column positions start at 0.
  std::int64_t columnInt64(int column) const noexcept;
  std::string columnText(int column) const;

private:
  friend class SqliteDatabase;

  struct StatementDeleter {
    void operator()(sqlite3_stmt* statement) const noexcept;
  };

  explicit SqliteStatement(sqlite3_stmt* statement) noexcept;
  std::unique_ptr<sqlite3_stmt, StatementDeleter> statement_;
};

class SqliteDatabase;

class SqliteTransaction {
public:
  ~SqliteTransaction();
  SqliteTransaction(const SqliteTransaction&) = delete;
  SqliteTransaction& operator=(const SqliteTransaction&) = delete;
  SqliteTransaction(SqliteTransaction&&) = delete;
  SqliteTransaction& operator=(SqliteTransaction&&) = delete;

  void commit();
  void requireActiveFor(const SqliteDatabase& database) const;

private:
  friend class SqliteDatabase;
  explicit SqliteTransaction(SqliteDatabase& database);
  SqliteDatabase& database_;
  bool active_;
};

class SqliteDatabase {
public:
  explicit SqliteDatabase(const std::filesystem::path& databasePath);
  ~SqliteDatabase() = default;

  SqliteDatabase(const SqliteDatabase&) = delete;
  SqliteDatabase& operator=(const SqliteDatabase&) = delete;

  // The database must outlive statements prepared on its connection.
  SqliteStatement prepare(const char* sql);
  // Transactions cannot be nested. The database must outlive the transaction.
  SqliteTransaction beginTransaction();
  std::int64_t lastInsertId() const noexcept;
  std::int64_t changedRows() const noexcept;

private:
  friend class SqliteTransaction;

  struct ConnectionDeleter {
    void operator()(sqlite3* connection) const noexcept;
  };

  void initializeSchema();
  void seedBasicTemplate(std::int64_t typeId);
  void execute(const char* sql);

  std::unique_ptr<sqlite3, ConnectionDeleter> connection_;
};

}
