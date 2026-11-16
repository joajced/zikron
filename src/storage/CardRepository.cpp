#include <zikron/storage/CardRepository.hpp>
#include <zikron/storage/SqliteDatabase.hpp>

namespace zikron::storage {

CardRepository::CardRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

bool CardRepository::saveCard(const zikron::cards::Card& card) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  constexpr auto sql = R"sql(
    INSERT INTO cards (
      id, deck_id, date_created, date_modified, state, new_position,
      remaining_steps, scheduled_secs, elapsed_secs,
      scheduled_days, elapsed_days, lapses,
      learning_stability, learning_difficulty, review_stability, review_difficulty
    ) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16)
    ON CONFLICT(id) DO UPDATE SET
      deck_id = excluded.deck_id,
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
    auto statement = database_.prepare(sql);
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

    // Explicit storage tags: independent of the variant's alternative ordering.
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
  } catch (const SqliteError& error) {
    if (error.isForeignKeyViolation()) {
      lastSaveError_ = SaveError::MissingDeck;
    }
    lastError_ = error.what();
    return false;
  }
  lastSaveError_ = SaveError::None;
  return true;
}

CardRepository::SaveError CardRepository::getLastSaveError() const noexcept {
  return lastSaveError_;
}

const std::string& CardRepository::getLastError() const noexcept {
  return lastError_;
}

}
