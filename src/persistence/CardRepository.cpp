#include <zikron/persistence/CardRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {
namespace {

constexpr auto selectCard = R"sql(
  SELECT id, deck_id, date_created, date_modified, state, new_position,
         remaining_steps, scheduled_secs, elapsed_secs,
         scheduled_days, elapsed_days, lapses,
         learning_stability, learning_difficulty, review_stability, review_difficulty,
         card_type_id
  FROM cards
)sql";

std::uint32_t readUnsigned(SqliteStatement& statement, int column) {
  const auto value = statement.columnInt64(column);
  if (statement.isNull(column) || value < 0
      || value > std::numeric_limits<std::uint32_t>::max()) {
    throw std::runtime_error{"Invalid stored scheduling integer"};
  }
  return static_cast<std::uint32_t>(value);
}

std::optional<scheduling::FsrsMemoryState> readMemory(SqliteStatement& statement, int column) {
  if (statement.isNull(column) && statement.isNull(column + 1)) return std::nullopt;
  const auto stability = statement.columnDouble(column);
  const auto difficulty = statement.columnDouble(column + 1);
  if (statement.isNull(column) || statement.isNull(column + 1)
      || !std::isfinite(stability) || !std::isfinite(difficulty)
      || std::abs(stability) > std::numeric_limits<float>::max()
      || std::abs(difficulty) > std::numeric_limits<float>::max()) {
    throw std::runtime_error{"Invalid stored memory state"};
  }
  return scheduling::FsrsMemoryState{
    static_cast<float>(stability), static_cast<float>(difficulty)};
}

}

CardRepository::CardRepository(SqliteDatabase& database) noexcept
  : database_{database}
  , lastSaveError_{SaveError::None}
{}

bool CardRepository::saveCard(const zikron::cards::Card& card) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  constexpr auto sql = R"sql(
    INSERT INTO cards (
      id, deck_id, date_created, date_modified, state, new_position,
      remaining_steps, scheduled_secs, elapsed_secs,
      scheduled_days, elapsed_days, lapses,
      learning_stability, learning_difficulty, review_stability, review_difficulty, card_type_id
    ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17)
    ON CONFLICT(id) DO UPDATE SET
      deck_id = excluded.deck_id,
      card_type_id = excluded.card_type_id,
      date_modified = excluded.date_modified,
      state = excluded.state,
      new_position = excluded.new_position,
      remaining_steps = excluded.remaining_steps,
      scheduled_secs = excluded.scheduled_secs,
      elapsed_secs = excluded.elapsed_secs,
      scheduled_days = excluded.scheduled_days,
      elapsed_days = excluded.elapsed_days,
      lapses = excluded.lapses,
      learning_stability = excluded.learning_stability,
      learning_difficulty = excluded.learning_difficulty,
      review_stability = excluded.review_stability,
      review_difficulty = excluded.review_difficulty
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
    statement.bindInt64(17, card.getCardTypeId());
    statement.bindText(1, card.getId().toString());
    statement.bindInt64(2, card.getDeckId());
    statement.bindInt64(3, card.getDateCreated().time_since_epoch().count());
    statement.bindInt64(4, card.getDateModified().time_since_epoch().count());

    const auto bindMemory = [&](int index, const std::optional<scheduling::FsrsMemoryState>& memory) {
      if (memory) {
        if (!std::isfinite(memory->stability_) || !std::isfinite(memory->difficulty_)) {
          lastError_ = "Memory state must contain finite numbers";
          return;
        }
        statement.bindDouble(index, memory->stability_);
        statement.bindDouble(index + 1, memory->difficulty_);
      }
    };
    const auto bindLearning = [&](const scheduling::LearnState& state) {
      statement.bindInt64(7, state.remainingSteps_);
      statement.bindInt64(8, state.scheduledSecs_);
      statement.bindInt64(9, state.elapsedSecs_);
      bindMemory(13, state.memoryState_);
    };
    const auto bindReview = [&](const scheduling::ReviewState& state) {
      statement.bindInt64(10, state.scheduledDays_);
      statement.bindInt64(11, state.elapsedDays_);
      statement.bindInt64(12, state.lapses_);
      bindMemory(15, state.memoryState_);
    };

    // Explicit persistence tags: independent of the variant's alternative ordering.
    // Unbound parameters are NULL, clearing irrelevant fields on state changes.
    std::visit([&](const auto& state) {
      using StateType = std::remove_cvref_t<decltype(state)>;
      if constexpr (std::is_same_v<StateType, scheduling::NewState>) {
        statement.bindInt64(5, 0);
        statement.bindInt64(6, state.position_);
      } else if constexpr (std::is_same_v<StateType, scheduling::LearnState>) {
        statement.bindInt64(5, 1);
        bindLearning(state);
      } else if constexpr (std::is_same_v<StateType, scheduling::ReviewState>) {
        statement.bindInt64(5, 2);
        bindReview(state);
      } else if constexpr (std::is_same_v<StateType, scheduling::RelearnState>) {
        statement.bindInt64(5, 3);
        bindLearning(state.learning_);
        bindReview(state.review_);
      }
    }, card.getSchedulingState().getState());

    if (!lastError_.empty()) {
      return false;
    }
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
    statement.columnInt64(1), statement.columnInt64(16),
    TimestampSecs{std::chrono::seconds{statement.columnInt64(2)}},
    TimestampSecs{std::chrono::seconds{statement.columnInt64(3)}}};
  const auto learning = [&] {
    return scheduling::LearnState{
      .remainingSteps_=readUnsigned(statement, 6),
      .scheduledSecs_=readUnsigned(statement, 7),
      .elapsedSecs_=readUnsigned(statement, 8),
      .memoryState_=readMemory(statement, 12)};
  };
  const auto review = [&] {
    return scheduling::ReviewState{
      .scheduledDays_=readUnsigned(statement, 9),
      .elapsedDays_=readUnsigned(statement, 10),
      .lapses_=readUnsigned(statement, 11),
      .memoryState_=readMemory(statement, 14)};
  };
  if (statement.isNull(4)) throw std::runtime_error{"Missing stored card state"};
  switch (statement.columnInt64(4)) {
    case 0: result.setSchedulingState(scheduling::NewState{.position_=readUnsigned(statement, 5)}); break;
    case 1: result.setSchedulingState(learning()); break;
    case 2: result.setSchedulingState(review()); break;
    case 3: result.setSchedulingState(scheduling::RelearnState{.learning_=learning(), .review_=review()}); break;
    default: throw std::runtime_error{"Unknown stored card state"};
  }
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
