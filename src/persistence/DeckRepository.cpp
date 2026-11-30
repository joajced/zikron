#include <json/json.h>
#include <zikron/persistence/DeckRepository.hpp>
#include "DeckOptionsConfig.hpp"
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {
namespace {

decks::DeckOptionsGroup readOptions(const SqliteStatement& row) {
  Json::Value config;
  Json::Reader reader;
  if (!reader.parse(row.columnText(2), config) || !config.isObject()
      || !config["newCardsPerDay"].isInt() || config["newCardsPerDay"].asInt() < 0
      || !config["maximumReviewsPerDay"].isInt() || config["maximumReviewsPerDay"].asInt() < 0) {
    throw std::runtime_error{"Invalid stored deck options"};
  }
  return {row.columnInt64(0), row.columnText(1),
          config["newCardsPerDay"].asInt(), config["maximumReviewsPerDay"].asInt()};
}

}


DeckRepository::DeckRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

bool DeckRepository::saveDeck(zikron::decks::Deck& deck) {
  lastError_.clear();
  const bool inserting = deck.getId() == 0;
  const auto sql = inserting
    ? "INSERT INTO decks (name, date_created, date_modified, icon, deck_options_group_id) VALUES (?1, ?2, ?3, ?4, ?5)"
    : "UPDATE decks SET name=?1, date_modified=?3, icon=?4 WHERE id=?5";
  try {
    auto transaction = database_.beginTransaction();
    auto groupId = deck.getDeckOptionsGroupId();
    if (inserting) {
      auto group = database_.prepare("INSERT INTO deck_options_groups (config) VALUES (?1)");
      group.bindText(1, deckOptionsConfig());
      group.execute();
      groupId = database_.lastInsertId();
    }
    auto statement = database_.prepare(sql);
    statement.bindText(1, deck.getName());
    if (inserting) {
      statement.bindInt64(2, deck.getDateCreated().time_since_epoch().count());
      statement.bindInt64(5, groupId);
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
                      deck.getName(), deck.getDateCreated(), deck.getDateModified(), deck.getIcon(), groupId};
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
    SELECT id, name, date_created, date_modified, icon, deck_options_group_id FROM decks WHERE id = ?1
  )sql";
  auto statement = database_.prepare(sql);
  statement.bindInt64(1, id);
  if (!statement.step()) {
    return std::nullopt;
  }

  return decks::Deck{
    statement.columnInt64(0), statement.columnText(1),
    decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}},
    decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}, statement.columnText(4), statement.columnInt64(5)};
}

std::vector<decks::Deck> DeckRepository::findAllDecks(bool includeEmptyDefault) {
  auto statement = database_.prepare(R"sql(
    SELECT id, name, date_created, date_modified, icon, deck_options_group_id FROM decks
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
      decks::TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}, statement.columnText(4), statement.columnInt64(5));
  }
  return result;
}

bool DeckRepository::deleteDeck(std::int64_t id) {
  auto transaction = database_.beginTransaction();

  const auto existing = findDeckById(id);
  if (!existing) return false;
  auto cards = database_.prepare("DELETE FROM cards WHERE deck_id=?1");
  cards.bindInt64(1, id);
  cards.execute();

  auto deck = database_.prepare("DELETE FROM decks WHERE id=?1");
  deck.bindInt64(1, id);
  deck.execute();
  if (database_.changedRows() == 0) return false;

  auto group = database_.prepare("DELETE FROM deck_options_groups WHERE id=?1 AND NOT EXISTS (SELECT 1 FROM decks WHERE deck_options_group_id=?1)");
  group.bindInt64(1, existing->getDeckOptionsGroupId());
  group.execute();

  transaction.commit();
  return true;
}

std::optional<decks::DeckOptionsGroup> DeckRepository::findDeckOptions(std::int64_t deckId) {
  auto statement = database_.prepare(
    "SELECT g.id, d.name, g.config FROM decks d JOIN deck_options_groups g ON g.id=d.deck_options_group_id WHERE d.id=?1");
  statement.bindInt64(1, deckId);
  if (!statement.step()) return std::nullopt;
  return readOptions(statement);
}

std::map<std::int64_t, decks::DeckOptionsGroup> DeckRepository::findAllDeckOptions() {
  auto statement = database_.prepare(
    "SELECT g.id, d.name, g.config, d.id FROM decks d JOIN deck_options_groups g ON g.id=d.deck_options_group_id ORDER BY d.id");
  std::map<std::int64_t, decks::DeckOptionsGroup> result;
  while (statement.step()) result.emplace(statement.columnInt64(3), readOptions(statement));
  return result;
}

bool DeckRepository::saveDeckOptions(const decks::DeckOptionsGroup& options) {
  if (options.newCardsPerDay < 0 || options.maximumReviewsPerDay < 0) {
    throw std::invalid_argument{"Daily limits must be nonnegative integers"};
  }
  auto statement = database_.prepare("UPDATE deck_options_groups SET config=?1 WHERE id=?2");
  statement.bindText(1, deckOptionsConfig(options.newCardsPerDay, options.maximumReviewsPerDay));
  statement.bindInt64(2, options.id);
  statement.execute();
  return database_.changedRows() != 0;
}

const std::string& DeckRepository::getLastError() const noexcept {
  return lastError_;
}

}
