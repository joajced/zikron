#include "CardSerialization.hpp"
#include "BrowseSearch.hpp"
#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {
namespace {

constexpr auto selectCard = R"sql(
  SELECT id, deck_id, date_created, date_modified, template_id,
         fields, tags, sort_field, review_phase, memory_state, due_date, last_review_date, learning_step
  FROM cards
)sql";

void bindDate(SqliteStatement& statement, const int parameter, const std::optional<TimestampSecs> date) {
  if (date) statement.bindInt64(parameter, date->time_since_epoch().count());
  else statement.bindNull(parameter);
}

std::string browseWhere(const cards::BrowseQuery& query, std::string_view search) {
  if ((query.deckId && *query.deckId <= 0) || (query.templateId && *query.templateId <= 0)
      || (query.deckId.has_value() + query.templateId.has_value() + query.tag.has_value() + query.untagged + query.reviewPhase.has_value()) > 1
      || (query.reviewPhase && (*query.reviewPhase < review::ReviewPhase::New
                            || *query.reviewPhase > review::ReviewPhase::Review))) {
    throw std::invalid_argument{"Invalid Browse filter"};
  }
  std::string where;
  if (query.deckId) where = " WHERE deck_id=?1";
  if (query.templateId) where = " WHERE template_id=?1";
  if (query.tag) where = " WHERE EXISTS (SELECT 1 FROM json_each(cards.tags) WHERE value=?1)";
  if (query.untagged) where = " WHERE json_array_length(cards.tags)=0";
  if (query.reviewPhase) where = " WHERE review_phase=?1";
  if (!search.empty()) {
    where += where.empty() ? " WHERE " : " AND ";
    where += R"sql(EXISTS (
      SELECT 1 FROM card_browse_text AS text WHERE text.card_id=cards.id
        AND (browse_contains(text.search_sort_field, ?3) OR browse_contains(text.search_answer, ?3))
    ))sql";
  }
  return where;
}

void bindBrowseFilter(SqliteStatement& statement, const cards::BrowseQuery& query, std::string_view search) {
  if (query.deckId) statement.bindInt64(1, *query.deckId);
  if (query.templateId) statement.bindInt64(1, *query.templateId);
  if (query.tag) statement.bindText(1, *query.tag);
  if (query.reviewPhase) statement.bindInt64(1, static_cast<std::int32_t>(*query.reviewPhase));
  if (!search.empty()) statement.bindText(3, search);
}

std::string cardIdsJson(const std::vector<Uuid>& ids) {
  Json::Value values{Json::arrayValue};
  for (const auto& id : ids) values.append(id.toString());
  return serialization::write(values);
}

}

CardRepository::CardRepository(SqliteDatabase& database) noexcept
  : database_{database}
  , lastSaveError_{SaveError::None}
{}

SqliteTransaction CardRepository::beginTransaction() {
  return database_.beginTransaction();
}

std::vector<std::size_t> CardRepository::findImportDuplicates(
    std::int64_t deckId, std::int64_t templateId, const Uuid& fieldId,
    std::span<const std::string_view> values) {
  std::vector<std::string> keys;
  keys.reserve(values.size());
  for (const auto value : values) {
    auto key = serialization::plainFieldText(value);
    if (key.empty()) throw std::invalid_argument{"Each imported card needs text in the template's first field."};
    keys.push_back(std::move(key));
  }
  std::unordered_set<std::string_view> remaining{keys.begin(), keys.end()};
  std::unordered_set<std::string_view> seen;
  auto stored = database_.prepare(R"sql(
    SELECT json_extract(fields, ?3) FROM cards
    WHERE deck_id=?1 AND template_id=?2
  )sql");
  stored.bindInt64(1, deckId);
  stored.bindInt64(2, templateId);
  stored.bindText(3, "$." + fieldId.toString());
  while (!remaining.empty() && stored.step()) {
    if (stored.isNull(0)) continue;
    const auto key = serialization::plainFieldText(stored.columnText(0));
    const auto match = remaining.find(key);
    if (match != remaining.end()) {
      seen.insert(*match);
      remaining.erase(match);
    }
  }

  std::vector<std::size_t> duplicates;
  for (std::size_t i = 0; i < keys.size(); ++i) {
    if (!seen.insert(keys[i]).second) duplicates.push_back(i);
  }
  return duplicates;
}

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
    auto type = database_.prepare("SELECT sort_field_id FROM templates WHERE id=?1");
    type.bindInt64(1, card.getTemplateId());
    if (!type.step()) {
      lastSaveError_ = SaveError::MissingTemplate;
      lastError_ = "Template does not exist";
      return false;
    }
    const auto sortId = type.isNull(0) ? std::optional<Uuid>{}
      : Uuid::fromString(type.columnText(0));
    const auto definitions = browse_search::orderedFields(database_, card.getTemplateId());
    for (const auto& id : card.getFields() | std::views::keys) {
      if (std::ranges::find(definitions, id) == definitions.end()) {
        lastSaveError_ = SaveError::InvalidField;
        lastError_ = "Field does not belong to the template";
        return false;
      }
    }
    if (card.getMemoryState().has_value() != card.getLastReviewDate().has_value()) {
      throw std::invalid_argument{"Memory state and last review date must both be present or absent"};
    }
    const auto id = card.getId().toString();
    const auto fields = serialization::write(serialization::fieldsToJson(card.getFields()));
    std::optional<std::string> cachedSortValue;
    {
      auto previous = database_.prepare(R"sql(
        SELECT sort_field FROM cards JOIN card_browse_text ON card_browse_text.card_id=cards.id
        WHERE id=?1 AND template_id=?2 AND fields=?3
      )sql");
      previous.bindText(1, id);
      previous.bindInt64(2, card.getTemplateId());
      previous.bindText(3, fields);
      if (previous.step()) cachedSortValue = previous.columnText(0);
    }
    auto sortValue = cachedSortValue ? *cachedSortValue : serialization::sortField(card.getFields(), sortId);
    auto statement = database_.prepare(R"sql(
      INSERT INTO cards (id, deck_id, date_created, date_modified, template_id,
                         fields, tags, sort_field, review_phase, memory_state, due_date, last_review_date, learning_step)
      VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13)
      ON CONFLICT(id) DO UPDATE SET
        deck_id=excluded.deck_id, date_modified=excluded.date_modified,
        template_id=excluded.template_id, fields=excluded.fields,
        tags=excluded.tags, sort_field=excluded.sort_field, review_phase=excluded.review_phase,
        memory_state=excluded.memory_state, due_date=excluded.due_date,
        last_review_date=excluded.last_review_date, learning_step=excluded.learning_step
    )sql");
    statement.bindText(1, id);
    statement.bindInt64(2, card.getDeckId());
    statement.bindInt64(3, card.getDateCreated().time_since_epoch().count());
    statement.bindInt64(4, card.getDateModified().time_since_epoch().count());
    statement.bindInt64(5, card.getTemplateId());
    statement.bindText(6, fields);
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
    if (!cachedSortValue) browse_search::store(database_, id, sortValue, card.getFields(), definitions);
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

std::vector<cards::Card> CardRepository::findNextIntradayCards(std::int64_t deckId, TimestampSecs dayStart,
                                                               TimestampSecs dueThrough, bool allowReviews, std::int64_t limit) {
  const auto sql = std::string{selectCard} + R"sql(
    WHERE deck_id=?1 AND due_date<=?2 AND last_review_date>=?3
      AND (review_phase=1 OR (?4 AND review_phase=2))
    ORDER BY due_date, id LIMIT ?5
  )sql";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, deckId);
  statement.bindInt64(2, dueThrough.time_since_epoch().count());
  statement.bindInt64(3, dayStart.time_since_epoch().count());
  statement.bindInt64(4, allowReviews);
  statement.bindInt64(5, limit);
  std::vector<cards::Card> cards;
  while (statement.step()) cards.push_back(readCard(statement));
  return cards;
}

std::vector<cards::Card> CardRepository::findNextScheduledCards(std::int64_t deckId, TimestampSecs dayStart,
                                                                TimestampSecs dayEnd, bool allowReviews, std::int64_t limit) {
  const auto sql = std::string{selectCard} + R"sql(
    WHERE deck_id=?1 AND due_date<?2 AND (last_review_date IS NULL OR last_review_date<?3)
      AND (review_phase=1 OR (?4 AND review_phase=2))
    ORDER BY due_date, id LIMIT ?5
  )sql";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, deckId);
  statement.bindInt64(2, dayEnd.time_since_epoch().count());
  statement.bindInt64(3, dayStart.time_since_epoch().count());
  statement.bindInt64(4, allowReviews);
  statement.bindInt64(5, limit);
  std::vector<cards::Card> cards;
  while (statement.step()) cards.push_back(readCard(statement));
  return cards;
}

std::vector<cards::Card> CardRepository::findNextNewCards(std::int64_t deckId, std::int64_t limit) {
  const auto sql = std::string{selectCard}
    + " WHERE deck_id=?1 AND due_date IS NULL AND review_phase=0 ORDER BY date_created, id LIMIT ?2";
  auto statement = database_.prepare(sql.c_str());
  statement.bindInt64(1, deckId);
  statement.bindInt64(2, limit);
  std::vector<cards::Card> cards;
  while (statement.step()) cards.push_back(readCard(statement));
  return cards;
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

std::vector<cards::Card> CardRepository::findCardsByTemplateId(std::int64_t templateId) {
  const auto sql = std::string{selectCard} + " WHERE template_id=?1 ORDER BY date_created, id";
  return findCards(sql.c_str(), templateId);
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
  if (query.page < 0 || query.page > std::numeric_limits<std::int64_t>::max() / 50) {
    throw std::invalid_argument{"Invalid Browse page"};
  }
  const auto search = browse_search::normalize(query.search);
  const auto where = browseWhere(query, search);
  struct SortColumn {
    std::string_view expression;
    bool missingLast{false};
  };
  static const std::map<std::string_view, SortColumn> columns{
    {"sortField", {"COALESCE(card_browse_text.search_sort_field, browse_casefold(cards.sort_field))"}},
    {"dueDate", {"cards.due_date"}},
    {"dateModified", {"cards.date_modified"}},
    {"id", {"cards.id"}},
    {"deckName", {"browse_casefold(decks.name)"}},
    {"templateName", {"browse_casefold(templates.name)"}},
    {"dateCreated", {"cards.date_created"}},
    {"reviewPhase", {"cards.review_phase"}},
    {"learningStep", {"cards.learning_step", true}},
    {"lastReviewDate", {"cards.last_review_date", true}},
    {"longStability", {"CAST(json_extract(cards.memory_state, '$.s_long') AS REAL)", true}},
    {"shortStability", {"CAST(json_extract(cards.memory_state, '$.s_short') AS REAL)", true}},
    {"difficulty", {"CAST(json_extract(cards.memory_state, '$.d') AS REAL)", true}},
  };
  const auto column = columns.find(query.sort);
  if (column == columns.end()) throw std::invalid_argument{"Invalid Browse sort column"};
  auto transaction = database_.beginTransaction();
  auto count = database_.prepare(("SELECT count(*) FROM cards" + where).c_str());
  bindBrowseFilter(count, query, search);
  count.step();
  cards::CardPage result{{}, count.columnInt64(0)};
  const auto& [expression, missingLast] = column->second;
  const auto sql = R"sql(
    SELECT cards.id, cards.sort_field, cards.due_date, cards.date_modified, COALESCE(card_browse_text.answer, ''),
      cards.date_created, decks.name, templates.name, cards.tags,
      cards.review_phase, cards.learning_step, cards.last_review_date, cards.memory_state,
      cards.fields, cards.template_id, templates.front_field_ids
    FROM cards
    JOIN decks ON decks.id = cards.deck_id
    JOIN templates ON templates.id = cards.template_id
    LEFT JOIN card_browse_text ON card_browse_text.card_id = cards.id
  )sql" + where + " ORDER BY " + std::string{expression}
    + (query.descending ? " DESC" : " ASC") + (missingLast ? " NULLS LAST" : "")
    + ", cards.id ASC LIMIT 50 OFFSET ?2";
  auto rows = database_.prepare(sql.c_str());
  bindBrowseFilter(rows, query, search);
  rows.bindInt64(2, query.page * 50);
  std::map<std::int64_t, std::vector<Uuid>> questionFieldsByType;
  while (rows.step()) {
    const auto typeId = rows.columnInt64(14);
    auto [questionFields, newType] = questionFieldsByType.try_emplace(typeId);
    if (newType) {
      auto orderedFields = browse_search::orderedFields(database_, typeId);
      const auto configuredFront = serialization::parse(rows.columnText(15));
      if (configuredFront.empty()) {
        if (!orderedFields.empty()) orderedFields.resize(1, orderedFields.front());
      } else {
        std::set<Uuid> frontIds;
        for (const auto& id : configuredFront) frontIds.insert(Uuid::fromString(id.asString()));
        std::erase_if(orderedFields, [&](const auto& id) { return !frontIds.contains(id); });
      }
      questionFields->second = std::move(orderedFields);
    }
    const auto fields = serialization::fieldsFromJson(serialization::parse(rows.columnText(13)));
    const auto timestamp = [&](int index) { return TimestampSecs{std::chrono::seconds{rows.columnInt64(index)}}; };
    const auto optionalTimestamp = [&](int index) -> std::optional<TimestampSecs> {
      if (rows.isNull(index)) return std::nullopt;
      return timestamp(index);
    };
    result.items.push_back({
      .id = Uuid::fromString(rows.columnText(0)),
      .sortField = rows.columnText(1),
      .answer = browse_search::preview(rows.columnText(4)),
      .question = browse_search::preview(browse_search::summarizeFields(fields, questionFields->second)),
      .dueDate = optionalTimestamp(2),
      .dateModified = timestamp(3),
      .dateCreated = timestamp(5),
      .deckName = rows.columnText(6),
      .templateName = rows.columnText(7),
      .tags = serialization::tagsFromJson(serialization::parse(rows.columnText(8))),
      .reviewPhase = static_cast<review::ReviewPhase>(rows.columnInt64(9)),
      .learningStep = rows.isNull(10) ? std::nullopt : std::optional{static_cast<std::int32_t>(rows.columnInt64(10))},
      .lastReviewDate = optionalTimestamp(11),
      .memoryState = rows.isNull(12) ? std::nullopt : std::optional{serialization::memoryFromJson(serialization::parse(rows.columnText(12)))},
    });
  }
  transaction.commit();
  return result;
}
bool CardRepository::moveCard(const Uuid& id, std::int64_t deckId, TimestampSecs modifiedAt,
                              const SqliteTransaction& transaction) {
  transaction.requireActiveFor(database_);
  auto statement = database_.prepare(R"sql(
    UPDATE cards SET deck_id=?2, date_modified=?3
    WHERE id=?1 AND EXISTS (SELECT 1 FROM decks WHERE id=?2)
  )sql");
  statement.bindText(1, id.toString());
  statement.bindInt64(2, deckId);
  statement.bindInt64(3, modifiedAt.time_since_epoch().count());
  statement.execute();
  return database_.changedRows() != 0;
}

bool CardRepository::deleteCard(const Uuid& id) {
  auto statement = database_.prepare("DELETE FROM cards WHERE id=?1");
  statement.bindText(1, id.toString());
  statement.execute();
  return database_.changedRows() != 0;
}
std::vector<Uuid> CardRepository::findMatchingCardIds(const cards::BrowseQuery& query,
                                                        const std::set<Uuid>& excludedIds) {
  const auto search = browse_search::normalize(query.search);
  const auto sql = "SELECT id FROM cards" + browseWhere(query, search) + " ORDER BY id";
  auto statement = database_.prepare(sql.c_str());
  bindBrowseFilter(statement, query, search);
  std::vector<Uuid> ids;
  while (statement.step()) {
    const auto id = Uuid::fromString(statement.columnText(0));
    if (!excludedIds.contains(id)) ids.push_back(id);
  }
  return ids;
}

std::int64_t CardRepository::deleteCards(const std::vector<Uuid>& ids) {
  auto transaction = database_.beginTransaction();
  auto statement = database_.prepare("DELETE FROM cards WHERE id IN (SELECT value FROM json_each(?1))");
  statement.bindText(1, cardIdsJson(ids));
  statement.execute();
  const auto deleted = database_.changedRows();
  if (deleted != std::ssize(ids)) {
    throw std::out_of_range{"The selection has changed. Close the dialog and select the cards again."};
  }
  transaction.commit();
  return deleted;
}

std::int64_t CardRepository::addTagsToCards(const std::vector<Uuid>& ids, const std::set<std::string>& tags) {
  auto transaction = database_.beginTransaction();
  const auto selection = cardIdsJson(ids);
  auto count = database_.prepare("SELECT count(*) FROM cards WHERE id IN (SELECT value FROM json_each(?1))");
  count.bindText(1, selection);
  count.step();
  if (count.columnInt64(0) != std::ssize(ids)) {
    throw std::out_of_range{"The selection has changed. Select the cards again."};
  }
  auto statement = database_.prepare(R"sql(
    UPDATE cards
    SET tags = (SELECT json_group_array(value) FROM (
      SELECT value FROM json_each(cards.tags)
      UNION SELECT value FROM json_each(?2)
      ORDER BY value
    )), date_modified = ?3
    WHERE id IN (SELECT value FROM json_each(?1))
      AND EXISTS (
        SELECT value FROM json_each(?2)
        EXCEPT SELECT value FROM json_each(cards.tags)
      )
  )sql");
  statement.bindText(1, selection);
  statement.bindText(2, serialization::write(serialization::tagsToJson(tags)));
  statement.bindInt64(3, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()).time_since_epoch().count());
  statement.execute();
  const auto updated = database_.changedRows();
  transaction.commit();
  return updated;
}

std::vector<std::string> CardRepository::findTags() {
  auto statement = database_.prepare("SELECT DISTINCT value FROM cards, json_each(cards.tags) WHERE type='text' ORDER BY value");
  std::vector<std::string> tags;
  while (statement.step()) tags.push_back(statement.columnText(0));
  return tags;
}
}
