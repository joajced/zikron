#include "CardSerialization.hpp"
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {
namespace {

constexpr auto selectCard = R"sql(
  SELECT id, deck_id, date_created, date_modified, card_type_id,
         fields, tags, sort_field, review_phase, memory_state, due_date, last_review_date, learning_step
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
  auto previousSortField = card.getSortField();
  try {
    auto transaction = database_.beginTransaction();
    if (!saveCard(card, transaction)) return false;
    transaction.commit();
    return true;
  } catch (const std::exception& error) {
    card.setSortField(std::move(previousSortField));
    lastSaveError_ = SaveError::Database;
    lastError_ = error.what();
    return false;
  }
}

bool CardRepository::saveCard(cards::Card& card, const SqliteTransaction& transaction) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  try {
    transaction.requireActiveFor(database_);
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
      INSERT INTO cards (id, deck_id, date_created, date_modified, card_type_id,
                         fields, tags, sort_field, review_phase, memory_state, due_date, last_review_date, learning_step)
      VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13)
      ON CONFLICT(id) DO UPDATE SET
        deck_id=excluded.deck_id, date_modified=excluded.date_modified,
        card_type_id=excluded.card_type_id, fields=excluded.fields,
        tags=excluded.tags, sort_field=excluded.sort_field, review_phase=excluded.review_phase,
        memory_state=excluded.memory_state, due_date=excluded.due_date,
        last_review_date=excluded.last_review_date, learning_step=excluded.learning_step
    )sql");
    statement.bindText(1, card.getId().toString());
    statement.bindInt64(2, card.getDeckId());
    statement.bindInt64(3, card.getDateCreated().time_since_epoch().count());
    statement.bindInt64(4, card.getDateModified().time_since_epoch().count());
    statement.bindInt64(5, card.getCardTypeId());
    statement.bindText(6, serialization::write(serialization::fieldsToJson(card.getFields())));
    statement.bindText(7, serialization::write(serialization::tagsToJson(card.getTags())));
    statement.bindText(8, sortValue);
    statement.bindInt64(9, static_cast<std::int32_t>(card.getReviewPhase()));
    if (const auto state = card.getMemoryState()) {
      statement.bindText(10, serialization::write(serialization::memoryToJson(*state)));
    } else {
      statement.bindNull(10);
    }
    bindDate(statement, 11, card.getDueDate());
    bindDate(statement, 12, card.getLastReviewDate());
    if (const auto step = card.getLearningStep()) statement.bindInt64(13, *step);
    else statement.bindNull(13);
    statement.execute();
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
      statement.columnInt64(1), statement.columnInt64(4),
      TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}},
      TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}};
    card.setFields(serialization::fieldsFromJson(serialization::parse(statement.columnText(5))));
    card.setTags(serialization::tagsFromJson(serialization::parse(statement.columnText(6))));
    card.setSortField(statement.columnText(7));
    const auto phase = statement.columnInt64(8);
    if (phase < 0 || phase > 2) throw std::invalid_argument{"Invalid stored review phase"};
    card.setReviewPhase(static_cast<review::ReviewPhase>(phase));
    const bool learning = card.getReviewPhase() == review::ReviewPhase::Learning;
    if (learning == statement.isNull(12)) throw std::invalid_argument{"Inconsistent learning step"};
    if (learning) {
      const auto step = statement.columnInt64(12);
      if (step < 0 || step > std::numeric_limits<std::int32_t>::max()) {
        throw std::invalid_argument{"Invalid stored learning step"};
      }
      card.setLearningStep(static_cast<std::int32_t>(step));
    }
    if (!statement.isNull(9)) {
      card.setMemoryState(serialization::memoryFromJson(serialization::parse(statement.columnText(9))));
    }
    if (!statement.isNull(10)) card.setDueDate(TimestampSecs{std::chrono::seconds{statement.columnInt64(10)}});
    if (!statement.isNull(11)) card.setLastReviewDate(TimestampSecs{std::chrono::seconds{statement.columnInt64(11)}});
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

std::optional<cards::Card> CardRepository::findNextIntradayCard(std::int64_t deckId, TimestampSecs dayStart,
                                                               TimestampSecs dueThrough, bool allowReviews) {
  const auto sql = std::string{selectCard} + R"sql(
    WHERE deck_id=?1 AND due_date<=?2 AND last_review_date>=?3
      AND (review_phase=1 OR (?4 AND review_phase=2))
    ORDER BY due_date, id LIMIT 1
  )sql";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, deckId);
  statement.bindInt64(2, dueThrough.time_since_epoch().count());
  statement.bindInt64(3, dayStart.time_since_epoch().count());
  statement.bindInt64(4, allowReviews);
  if (!statement.step()) return std::nullopt;
  return readCard(statement);
}

std::optional<cards::Card> CardRepository::findNextScheduledCard(std::int64_t deckId, TimestampSecs dayStart,
                                                                TimestampSecs dayEnd, bool allowReviews) {
  const auto sql = std::string{selectCard} + R"sql(
    WHERE deck_id=?1 AND due_date<?2 AND (last_review_date IS NULL OR last_review_date<?3)
      AND (review_phase=1 OR (?4 AND review_phase=2))
    ORDER BY due_date, id LIMIT 1
  )sql";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, deckId);
  statement.bindInt64(2, dayEnd.time_since_epoch().count());
  statement.bindInt64(3, dayStart.time_since_epoch().count());
  statement.bindInt64(4, allowReviews);
  if (!statement.step()) return std::nullopt;
  return readCard(statement);
}

std::optional<cards::Card> CardRepository::findNextNewCard(std::int64_t deckId) {
  const auto sql = std::string{selectCard}
    + " WHERE deck_id=?1 AND due_date IS NULL AND review_phase=0 ORDER BY date_created, id LIMIT 1";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, deckId);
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


std::map<std::int64_t, review::ReviewCounts> CardRepository::countCardsForReview(TimestampSecs dueBefore, std::optional<std::int64_t> deckId) {
  auto sql = std::string{R"sql(
    SELECT decks.id,
      count(CASE WHEN cards.review_phase=0 THEN 1 END),
      count(CASE WHEN cards.review_phase=1 AND cards.due_date<?1 THEN 1 END),
      count(CASE WHEN cards.review_phase=2 AND cards.due_date<?1 THEN 1 END)
    FROM decks LEFT JOIN cards ON cards.deck_id=decks.id
  )sql"};
  if (deckId) sql += " WHERE decks.id=?2";
  sql += " GROUP BY decks.id";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, dueBefore.time_since_epoch().count());
  if (deckId) statement.bindInt64(2, *deckId);
  std::map<std::int64_t, review::ReviewCounts> result;
  while (statement.step()) {
    result.emplace(statement.columnInt64(0), review::ReviewCounts{
      statement.columnInt64(1), statement.columnInt64(2), statement.columnInt64(3)});
  }
  return result;
}

cards::CardPage CardRepository::browseCards(const cards::BrowseQuery& query) {
  if (query.page < 0 || query.page > std::numeric_limits<std::int64_t>::max() / 50
      || (query.deckId && *query.deckId <= 0) || (query.cardTypeId && *query.cardTypeId <= 0)
      || (query.deckId.has_value() + query.cardTypeId.has_value() + query.tag.has_value() + query.untagged + query.reviewPhase.has_value()) > 1
      || (query.reviewPhase && (*query.reviewPhase < review::ReviewPhase::New
                            || *query.reviewPhase > review::ReviewPhase::Review))) {
    throw std::invalid_argument{"Invalid Browse filter or page"};
  }
  const std::map<std::string, std::string> columns{
    {"sortField", "sort_field"}, {"dueDate", "due_date"}, {"dateModified", "date_modified"}};
  const auto column = columns.find(query.sort);
  if (column == columns.end()) throw std::invalid_argument{"Invalid Browse sort column"};
  std::string where;
  if (query.deckId) where = " WHERE deck_id=?1";
  if (query.cardTypeId) where = " WHERE card_type_id=?1";
  if (query.tag) where = " WHERE EXISTS (SELECT 1 FROM json_each(cards.tags) WHERE value=?1)";
  if (query.untagged) where = " WHERE json_array_length(cards.tags)=0";
  if (query.reviewPhase) {
    where = " WHERE review_phase=?1";
  }
  const auto bindFilter = [&](SqliteStatement& statement) {
    if (query.deckId) statement.bindInt64(1, *query.deckId);
    if (query.cardTypeId) statement.bindInt64(1, *query.cardTypeId);
    if (query.tag) statement.bindText(1, *query.tag);
    if (query.reviewPhase) statement.bindInt64(1, static_cast<std::int32_t>(*query.reviewPhase));
  };
  auto transaction = database_.beginTransaction();
  auto count = database_.prepare(("SELECT count(*) FROM cards" + where).c_str());
  bindFilter(count);
  count.step();
  cards::CardPage result{{}, count.columnInt64(0)};
  const auto sql = "SELECT id, sort_field, due_date, date_modified, card_type_id, fields FROM cards" + where
    + " ORDER BY " + column->second + (query.descending ? " DESC" : " ASC") + ", id ASC LIMIT 50 OFFSET ?2";
  auto rows = database_.prepare(sql.c_str());
  bindFilter(rows);
  rows.bindInt64(2, query.page * 50);
  std::map<std::int64_t, std::vector<Uuid>> answerFields;
  while (rows.step()) {
    const auto typeId = rows.columnInt64(4);
    if (!answerFields.contains(typeId)) {
      auto definitions = database_.prepare("SELECT id FROM card_type_fields WHERE card_type_id=?1 ORDER BY position");
      definitions.bindInt64(1, typeId);
      bool question = true;
      auto& ids = answerFields[typeId];
      while (definitions.step()) {
        if (!question) ids.push_back(Uuid::fromString(definitions.columnText(0)));
        question = false;
      }
    }
    const auto fields = serialization::fieldsFromJson(serialization::parse(rows.columnText(5)));
    std::string answer;
    for (const auto& id : answerFields.at(typeId)) {
      const auto text = serialization::sortField(fields, id);
      if (!text.empty()) {
        if (!answer.empty()) answer += " · ";
        answer += text;
      }
      if (answer.size() >= 240) break;
    }
    if (answer.size() > 240) {
      std::size_t end = 240;
      while (end > 0 && (static_cast<unsigned char>(answer[end]) & 0xC0) == 0x80) --end;
      answer.resize(end);
      answer += "…";
    }
    result.items.push_back({Uuid::fromString(rows.columnText(0)), rows.columnText(1), std::move(answer),
      rows.isNull(2) ? std::optional<TimestampSecs>{} : TimestampSecs{std::chrono::seconds{rows.columnInt64(2)}},
      TimestampSecs{std::chrono::seconds{rows.columnInt64(3)}}});
  }
  transaction.commit();
  return result;
}
bool CardRepository::deleteCard(const Uuid& id) {
  auto statement = database_.prepare("DELETE FROM cards WHERE id=?1");
  statement.bindText(1, id.toString());
  statement.execute();
  return database_.changedRows() != 0;
}
std::vector<std::string> CardRepository::findTags() {
  auto statement = database_.prepare("SELECT DISTINCT value FROM cards, json_each(cards.tags) WHERE type='text' ORDER BY value");
  std::vector<std::string> tags;
  while (statement.step()) tags.push_back(statement.columnText(0));
  return tags;
}
}