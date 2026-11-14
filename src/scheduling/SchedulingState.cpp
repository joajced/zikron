#include <zikron/scheduling/SchedulingState.hpp>

zikron::scheduling::SchedulingState::SchedulingState(const NewState& state)
  : state_{state}
{}

zikron::scheduling::SchedulingState::SchedulingState(const LearnState& state)
  : state_{state}
{}

zikron::scheduling::SchedulingState::SchedulingState(const ReviewState& state)
  : state_{state}
{}

zikron::scheduling::SchedulingState::SchedulingState(const RelearnState& state)
  : state_{state}
{}

const zikron::scheduling::SchedulingState::State&
zikron::scheduling::SchedulingState::getState() const noexcept {
  return state_;
}

std::optional<zikron::scheduling::ReviewState>
zikron::scheduling::SchedulingState::getReviewState() const {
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

std::optional<zikron::scheduling::FsrsMemoryState>
zikron::scheduling::SchedulingState::getMemoryState() const {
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

zikron::scheduling::IntervalKind
zikron::scheduling::SchedulingState::getIntervalKind() const {
  return std::visit([](const auto& state) {
    return state.getIntervalKind();
  }, state_);
}

zikron::revlog::RevlogReviewKind
zikron::scheduling::SchedulingState::getRevlogKind() const {
  return std::visit([](const auto& state) {
    return state.getRevlogKind();
  }, state_);
}
