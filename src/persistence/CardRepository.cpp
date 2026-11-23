#include "CardSerialization.hpp"
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {
namespace {

constexpr auto selectCard = R"sql(
  SELECT id, deck_id, card_type_id, date_created, date_modified,
         fields, sort_field, tags, due_date, last_review_date, memory_state
  FROM cards
)sql";

void bindDate(SqliteStatement& statement, const int parameter, const std::optional<TimestampSecs> date) {
  if (date) statement.bindInt64(parameter, date->time_since_epoch().count());
  else statement.bindNull(parameter);
}

}

CardRepository::CardRepository(SqliteDatabase& database) noexcept
  : database_{database}
  , lastSaveError_{SaveError::None}
{}

bool CardRepository::saveCard(cards::Card& card) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  try {
    auto transaction = database_.beginTransaction();
    auto deck = database_.prepare("SELECT 1 FROM decks WHERE id=?1");
    deck.bindInt64(1, card.getDeckId());
    if (!deck.step()) {
      lastSaveError_ = SaveError::MissingDeck;
      lastError_ = "Deck does not exist";
      return false;
    }
    auto type = database_.prepare("SELECT sort_field_id FROM card_types WHERE id=?1");
    type.bindInt64(1, card.getCardTypeId());
    if (!type.step()) {
      lastSaveError_ = SaveError::MissingCardType;
      lastError_ = "Card type does not exist";
      return false;
    }
    const auto sortId = type.isNull(0) ? std::optional<Uuid>{}
      : Uuid::fromString(type.columnText(0));
    std::set<Uuid> definitions;
    auto fields = database_.prepare("SELECT id FROM card_type_fields WHERE card_type_id=?1");
    fields.bindInt64(1, card.getCardTypeId());
    while (fields.step()) definitions.insert(Uuid::fromString(fields.columnText(0)));
    for (const auto& id: card.getFields() | std::views::keys) {
      if (!definitions.contains(id)) {
        lastSaveError_ = SaveError::InvalidField;
        lastError_ = "Field does not belong to the card type";
        return false;
      }
    }
    if (card.getMemoryState().has_value() != card.getLastReviewDate().has_value()) {
      throw std::invalid_argument{"Memory state and last review date must both be present or absent"};
    }
    auto sortValue = serialization::sortField(card.getFields(), sortId);
    auto statement = database_.prepare(R"sql(
      INSERT INTO cards (id, deck_id, card_type_id, date_created, date_modified,
                         fields, sort_field, tags, due_date, last_review_date, memory_state)
      VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)
      ON CONFLICT(id) DO UPDATE SET
        deck_id=excluded.deck_id, card_type_id=excluded.card_type_id,
        date_modified=excluded.date_modified, fields=excluded.fields,
        sort_field=excluded.sort_field, tags=excluded.tags, due_date=excluded.due_date,
        last_review_date=excluded.last_review_date, memory_state=excluded.memory_state
    )sql");
    statement.bindText(1, card.getId().toString());
    statement.bindInt64(2, card.getDeckId());
    statement.bindInt64(3, card.getCardTypeId());
    statement.bindInt64(4, card.getDateCreated().time_since_epoch().count());
    statement.bindInt64(5, card.getDateModified().time_since_epoch().count());
    statement.bindText(6, serialization::write(serialization::fieldsToJson(card.getFields())));
    statement.bindText(7, sortValue);
    statement.bindText(8, serialization::write(serialization::tagsToJson(card.getTags())));
    bindDate(statement, 9, card.getDueDate());
    bindDate(statement, 10, card.getLastReviewDate());
    if (const auto state = card.getMemoryState()) {
      statement.bindText(11, serialization::write(serialization::memoryToJson(*state)));
    } else {
      statement.bindNull(11);
    }
    statement.execute();
    transaction.commit();
    card.setSortField(std::move(sortValue));
    lastSaveError_ = SaveError::None;
    return true;
  } catch (const std::exception& error) {
    lastError_ = error.what();
    return false;
  }
}

cards::Card CardRepository::readCard(const SqliteStatement& statement) {
  try {
    cards::Card card{Uuid::fromString(statement.columnText(0)),
      statement.columnInt64(1), statement.columnInt64(2),
      TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}},
      TimestampSecs{std::chrono::seconds{statement.columnInt64(4)}}};
    card.setFields(serialization::fieldsFromJson(serialization::parse(statement.columnText(5))));
    card.setSortField(statement.columnText(6));
    card.setTags(serialization::tagsFromJson(serialization::parse(statement.columnText(7))));
    if (!statement.isNull(8)) card.setDueDate(TimestampSecs{std::chrono::seconds{statement.columnInt64(8)}});
    if (!statement.isNull(9)) card.setLastReviewDate(TimestampSecs{std::chrono::seconds{statement.columnInt64(9)}});
    if (!statement.isNull(10)) {
      card.setMemoryState(serialization::memoryFromJson(serialization::parse(statement.columnText(10))));
    }
    if (card.getMemoryState().has_value() != card.getLastReviewDate().has_value()) {
      throw std::invalid_argument{"Inconsistent review state"};
    }
    return card;
  } catch (const std::invalid_argument& error) {
    throw std::runtime_error{std::string{"Invalid stored card: "} + error.what()};
  }
}

std::optional<cards::Card> CardRepository::findCardById(const Uuid& id) {
  const auto sql = std::string{selectCard} + " WHERE id=?1";
  auto statement = database_.prepare(sql.c_str());
  statement.bindText(1, id.toString());
  if (!statement.step()) return std::nullopt;
  return readCard(statement);
}

std::vector<cards::Card> CardRepository::findCards(const char* sql, std::int64_t id) {
  auto statement = database_.prepare(sql);
  statement.bindInt64(1, id);
  std::vector<cards::Card> result;
  while (statement.step()) result.push_back(readCard(statement));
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

const std::string& CardRepository::getLastError() const noexcept {
  return lastError_;
}

CardRepository::SaveError CardRepository::getLastSaveError() const noexcept {
  return lastSaveError_;
}

}