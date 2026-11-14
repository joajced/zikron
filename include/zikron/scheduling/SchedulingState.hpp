#pragma once

#include <zikron/revlog/RevlogReviewKind.hpp>
#include <zikron/scheduling/IntervalKind.hpp>
#include <zikron/scheduling/NewState.hpp>
#include <zikron/scheduling/LearnState.hpp>
#include <zikron/scheduling/ReviewState.hpp>
#include <zikron/scheduling/RelearnState.hpp>

import std;

namespace zikron::scheduling {

class SchedulingState {
public:
  using State = std::variant<NewState, LearnState, ReviewState, RelearnState>;

  SchedulingState(const NewState& state);
  SchedulingState(const LearnState& state);
  SchedulingState(const ReviewState& state);
  SchedulingState(const RelearnState& state);

  const State& getState() const noexcept;
  std::optional<ReviewState> getReviewState() const;
  std::optional<FsrsMemoryState> getMemoryState() const;
  IntervalKind getIntervalKind() const;
  revlog::RevlogReviewKind getRevlogKind() const;

private:
  State state_;
};

}
