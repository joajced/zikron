#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {
namespace {

constexpr auto selectCard = R"sql(
  SELECT id, deck_id, date_created, date_modified, card_type_id
  FROM cards
)sql";

}

CardRepository::CardRepository(SqliteDatabase& database) noexcept
  : database_{database}
  , lastSaveError_{SaveError::None}
{}

bool CardRepository::saveCard(const zikron::cards::Card& card) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  // Existing development databases require this legacy column on insert.
  // It is not part of Card; updates preserve any previously stored value.
  constexpr auto sql = R"sql(
    INSERT INTO cards (id, deck_id, date_created, date_modified, card_type_id, state)
    VALUES (?1, ?2, ?3, ?4, ?5, 0)
    ON CONFLICT(id) DO UPDATE SET
      deck_id = excluded.deck_id,
      card_type_id = excluded.card_type_id,
      date_modified = excluded.date_modified
  )sql";

  try {
    auto transaction = database_.beginTransaction();
    auto deck = database_.prepare("SELECT 1 FROM decks WHERE id=?1");
    deck.bindInt64(1, card.getDeckId());
    if (!deck.step()) {
      lastSaveError_ = SaveError::MissingDeck;
      lastError_ = "Deck does not exist";
      return false;
    }
    auto type = database_.prepare("SELECT 1 FROM card_types WHERE id=?1");
    type.bindInt64(1, card.getCardTypeId());
    if (!type.step()) {
      lastSaveError_ = SaveError::MissingCardType;
      lastError_ = "Card type does not exist";
      return false;
    }
    for (const auto& [id, value] : card.getFields()) {
      auto definition = database_.prepare(
        "SELECT 1 FROM card_type_fields WHERE card_type_id=?1 AND id=?2");
      definition.bindInt64(1, card.getCardTypeId());
      definition.bindText(2, id.toString());
      if (!definition.step()) {
        lastSaveError_ = SaveError::InvalidField;
        lastError_ = "Field does not belong to the card type";
        return false;
      }
    }

    // Remove old content before updating the type reference. Rollback restores it on failure.
    auto removeFields = database_.prepare("DELETE FROM card_field_values WHERE card_id=?1");
    removeFields.bindText(1, card.getId().toString());
    removeFields.execute();
    auto removeTags = database_.prepare("DELETE FROM card_tags WHERE card_id=?1");
    removeTags.bindText(1, card.getId().toString());
    removeTags.execute();

    auto statement = database_.prepare(sql);
    statement.bindInt64(5, card.getCardTypeId());
    statement.bindText(1, card.getId().toString());
    statement.bindInt64(2, card.getDeckId());
    statement.bindInt64(3, card.getDateCreated().time_since_epoch().count());
    statement.bindInt64(4, card.getDateModified().time_since_epoch().count());

    statement.execute();
    for (const auto& [id, value] : card.getFields()) {
      auto field = database_.prepare(
        "INSERT INTO card_field_values (card_id, card_type_id, field_id, value)"
        " VALUES (?1, ?2, ?3, ?4)");
      field.bindText(1, card.getId().toString());
      field.bindInt64(2, card.getCardTypeId());
      field.bindText(3, id.toString());
      field.bindText(4, value);
      field.execute();
    }
    for (const auto& tag : card.getTags()) {
      auto statement = database_.prepare("INSERT INTO card_tags (card_id, tag) VALUES (?1, ?2)");
      statement.bindText(1, card.getId().toString());
      statement.bindText(2, tag);
      statement.execute();
    }
    auto review = database_.prepare(
      "INSERT INTO card_review_state (card_id, s_long, s_short, difficulty, last_review_date, due_date)"
      " VALUES (?1, ?2, ?3, ?4, ?5, ?6)"
      " ON CONFLICT(card_id) DO UPDATE SET s_long=excluded.s_long, s_short=excluded.s_short,"
      " difficulty=excluded.difficulty, last_review_date=excluded.last_review_date,"
      " due_date=excluded.due_date");
    review.bindText(1, card.getId().toString());
    if (const auto state = card.getMemoryState()) {
      review.bindDouble(2, state->s_long);
      review.bindDouble(3, state->s_short);
      review.bindDouble(4, state->d);
    } else {
      review.bindNull(2);
      review.bindNull(3);
      review.bindNull(4);
    }
    if (const auto date = card.getLastReviewDate()) {
      review.bindInt64(5, date->time_since_epoch().count());
    } else {
      review.bindNull(5);
    }
    if (const auto date = card.getDueDate()) {
      review.bindInt64(6, date->time_since_epoch().count());
    } else {
      review.bindNull(6);
    }
    review.execute();
    transaction.commit();
  } catch (const SqliteError& error) {
    lastError_ = error.what();
    return false;
  }
  lastSaveError_ = SaveError::None;
  return true;
}

cards::Card CardRepository::readCard(SqliteStatement& statement) {
  cards::Card result{
    Uuid::fromString(statement.columnText(0)),
    statement.columnInt64(1), statement.columnInt64(4),
    TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}},
    TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}};
  auto fields = database_.prepare(
    "SELECT field_id, value FROM card_field_values WHERE card_id=?1");
  fields.bindText(1, result.getId().toString());
  std::map<Uuid, std::string> values;
  while (fields.step()) {
    values.emplace(Uuid::fromString(fields.columnText(0)), fields.columnText(1));
  }
  result.setFields(std::move(values));
  auto tags = database_.prepare("SELECT tag FROM card_tags WHERE card_id=?1");
  tags.bindText(1, result.getId().toString());
  std::set<std::string> names;
  while (tags.step()) names.insert(tags.columnText(0));
  result.setTags(std::move(names));
  auto review = database_.prepare(
    "SELECT s_long, s_short, difficulty, last_review_date, due_date"
    " FROM card_review_state WHERE card_id=?1");
  review.bindText(1, result.getId().toString());
  if (review.step()) {
    if (!review.isNull(0)) {
      result.setMemoryState(zikron::review::MemoryState{
        review.columnDouble(0), review.columnDouble(1), review.columnDouble(2)});
    }
    if (!review.isNull(3)) {
      result.setLastReviewDate(TimestampSecs{std::chrono::seconds{review.columnInt64(3)}});
    }
    if (!review.isNull(4)) {
      result.setDueDate(TimestampSecs{std::chrono::seconds{review.columnInt64(4)}});
    }
  }
  return result;
}

std::optional<cards::Card> CardRepository::findCardById(const Uuid& id) {
  auto transaction = database_.beginTransaction();
  const auto sql = std::string{selectCard} + " WHERE id=?1";
  auto statement = database_.prepare(sql.c_str());
  statement.bindText(1, id.toString());
  if (!statement.step()) {
    transaction.commit();
    return std::nullopt;
  }
  auto result = readCard(statement);
  transaction.commit();
  return result;
}

std::vector<cards::Card> CardRepository::findCards(const char* sql, std::int64_t id) {
  auto transaction = database_.beginTransaction();
  auto statement = database_.prepare(sql);
  statement.bindInt64(1, id);
  std::vector<cards::Card> result;
  while (statement.step()) result.push_back(readCard(statement));
  transaction.commit();
  return result;
}

std::vector<cards::Card> CardRepository::findCardsByDeckId(std::int64_t deckId) {
  const auto sql = std::string{selectCard} + " WHERE deck_id=?1 ORDER BY date_created, id";
  return findCards(sql.c_str(), deckId);
}

std::vector<cards::Card> CardRepository::findCardsByCardTypeId(std::int64_t cardTypeId) {
  const auto sql = std::string{selectCard} + " WHERE card_type_id=?1 ORDER BY date_created, id";
  return findCards(sql.c_str(), cardTypeId);
}

CardRepository::SaveError CardRepository::getLastSaveError() const noexcept {
  return lastSaveError_;
}

const std::string& CardRepository::getLastError() const noexcept {
  return lastError_;
}

}
