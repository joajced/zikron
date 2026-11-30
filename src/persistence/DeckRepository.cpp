#include <zikron/persistence/DeckRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

DeckRepository::DeckRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

bool DeckRepository::saveDeck(zikron::decks::Deck& deck) {
  lastError_.clear();
  const bool inserting = deck.getId() == 0;
  const auto sql = inserting
    ? "INSERT INTO decks (name, date_created, date_modified, icon) VALUES (?1, ?2, ?3, ?4)"
    : "UPDATE decks SET name=?1, date_modified=?3, icon=?4 WHERE id=?5";
  try {
    auto transaction = database_.beginTransaction();
    auto statement = database_.prepare(sql);
    statement.bindText(1, deck.getName());
    if (inserting) {
      statement.bindInt64(2, deck.getDateCreated().time_since_epoch().count());
    } else {
      statement.bindInt64(5, deck.getId());
    }
    statement.bindInt64(3, deck.getDateModified().time_since_epoch().count());
    statement.bindText(4, deck.getIcon());
    statement.execute();

    if (!inserting && database_.changedRows() == 0) {
      lastError_ = "Deck does not exist in this database";
      return false;
    }
    decks::Deck saved{inserting ? database_.lastInsertId() : deck.getId(),
                      deck.getName(), deck.getDateCreated(), deck.getDateModified(), deck.getIcon()};
    transaction.commit();
    deck = std::move(saved);
  } catch (const SqliteError& error) {
    lastError_ = error.what();
    return false;
  }
  return true;
}

std::optional<zikron::decks::Deck> DeckRepository::findDeckById(std::int64_t id) {
  constexpr auto sql = R"sql(
    SELECT id, name, date_created, date_modified, icon FROM decks WHERE id = ?1
  )sql";
  auto statement = database_.prepare(sql);
  statement.bindInt64(1, id);
  if (!statement.step()) {
    return std::nullopt;
  }

  return decks::Deck{
    statement.columnInt64(0), statement.columnText(1),
    decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}},
    decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}, statement.columnText(4)};
}

std::vector<decks::Deck> DeckRepository::findAllDecks(bool includeEmptyDefault) {
  auto statement = database_.prepare(R"sql(
    SELECT id, name, date_created, date_modified, icon FROM decks
    WHERE ?1 OR id<>1 OR name<>'Default'
      OR EXISTS (SELECT 1 FROM cards WHERE deck_id=decks.id)
      OR NOT EXISTS (SELECT 1 FROM decks AS other WHERE other.id<>decks.id)
    ORDER BY id
  )sql");
  statement.bindInt64(1, includeEmptyDefault);
  std::vector<decks::Deck> result;
  while (statement.step()) {
    result.emplace_back(statement.columnInt64(0), statement.columnText(1),
      decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}},
      decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}, statement.columnText(4));
  }
  return result;
}

bool DeckRepository::deleteDeck(std::int64_t id) {
  auto transaction = database_.beginTransaction();

  auto cards = database_.prepare("DELETE FROM cards WHERE deck_id=?1");
  cards.bindInt64(1, id);
  cards.execute();

  auto deck = database_.prepare("DELETE FROM decks WHERE id=?1");
  deck.bindInt64(1, id);
  deck.execute();
  if (database_.changedRows() == 0) return false;

  transaction.commit();
  return true;
}

const std::string& DeckRepository::getLastError() const noexcept {
  return lastError_;
}

}
