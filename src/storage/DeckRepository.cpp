#include <zikron/storage/DeckRepository.hpp>
#include <zikron/storage/SqliteDatabase.hpp>

namespace zikron::storage {

DeckRepository::DeckRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

bool DeckRepository::saveDeck(zikron::decks::Deck& deck) {
  lastError_.clear();
  const bool inserting = deck.getId() == 0;
  const auto sql = inserting
    ? "INSERT INTO decks (name, date_created, date_modified) VALUES (?1, ?2, ?3)"
    : "UPDATE decks SET name=?1, date_modified=?3 WHERE id=?4";
  try {
    auto statement = database_.prepare(sql);
    statement.bindText(1, deck.getName());
    if (inserting) {
      statement.bindInt64(2, deck.getDateCreated().time_since_epoch().count());
    } else {
      statement.bindInt64(4, deck.getId());
    }
    statement.bindInt64(3, deck.getDateModified().time_since_epoch().count());
    statement.execute();

    if (inserting) {
      deck.id_ = database_.lastInsertId();
    } else if (database_.changedRows() == 0) {
      lastError_ = "Deck does not exist in this database";
      return false;
    }
  } catch (const SqliteError& error) {
    lastError_ = error.what();
    return false;
  }
  return true;
}

std::optional<zikron::decks::Deck> DeckRepository::findDeckById(std::int64_t id) {
  constexpr auto sql = R"sql(
    SELECT id, name, date_created, date_modified FROM decks WHERE id = ?1
  )sql";
  auto statement = database_.prepare(sql);
  statement.bindInt64(1, id);
  if (!statement.step()) {
    return std::nullopt;
  }

  decks::Deck deck{statement.columnText(1)};
  deck.id_ = statement.columnInt64(0);
  deck.dateCreated_ = decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}};
  deck.dateModified_ = decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}};
  return deck;
}

const std::string& DeckRepository::getLastError() const noexcept {
  return lastError_;
}

}
