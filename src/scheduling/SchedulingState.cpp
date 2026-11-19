#include <zikron/scheduling/SchedulingState.hpp>

namespace zikron::scheduling {

SchedulingState::SchedulingState(const NewState& state)
  : state_{state}
{}

SchedulingState::SchedulingState(const LearnState& state)
  : state_{state}
{}

SchedulingState::SchedulingState(const ReviewState& state)
  : state_{state}
{}

SchedulingState::SchedulingState(const RelearnState& state)
  : state_{state}
{}

const SchedulingState::State& SchedulingState::getState() const noexcept {
  return state_;
}

std::optional<ReviewState> SchedulingState::getReviewState() const {
  return std::visit([](const auto& state) -> std::optional<ReviewState> {
    using StateType = std::remove_cvref_t<decltype(state)>;
    if constexpr (std::is_same_v<StateType, ReviewState>) {
      return state;
    } else if constexpr (std::is_same_v<StateType, RelearnState>) {
      return state.review_;
    } else {
      return std::nullopt;
    }
  }, state_);
}

std::optional<FsrsMemoryState> SchedulingState::getMemoryState() const {
  return std::visit([](const auto& state) -> std::optional<FsrsMemoryState> {
    using StateType = std::remove_cvref_t<decltype(state)>;
    if constexpr (std::is_same_v<StateType, NewState>) {
      return std::nullopt;
    } else if constexpr (std::is_same_v<StateType, RelearnState>) {
      // The active learning component carries the current memory state.
      return state.learning_.memoryState_;
    } else {
      return state.memoryState_;
    }
  }, state_);
}

IntervalKind SchedulingState::getIntervalKind() const {
  return std::visit([](const auto& state) {
    return state.getIntervalKind();
  }, state_);
}

revlog::RevlogReviewKind SchedulingState::getRevlogKind() const {
  return std::visit([](const auto& state) {
    return state.getRevlogKind();
  }, state_);
}

}
