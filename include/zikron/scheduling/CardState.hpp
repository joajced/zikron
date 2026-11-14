#pragma once

#include <zikron/Card.hpp>
#include <zikron/scheduling/NewState.hpp>
#include <zikron/scheduling/LearnState.hpp>
#include <zikron/scheduling/ReviewState.hpp>
#include <zikron/scheduling/RelearnState.hpp>

import std;

namespace zikron::scheduling {

// Ordinary scheduling states, corresponding to Anki's NormalState.
class CardState {
public:
  CardState(const NewState& state);
  CardState(const LearnState& state);
  CardState(const ReviewState& state);
  CardState(const RelearnState& state);

  CardType getCardType() const noexcept;
  std::optional<ReviewState> getReviewState() const;
  bool isLeech() const;

  // TODO: Enable when the interval, review-log and scheduling types exist.
  /*
  IntervalKind getIntervalKind() const;
  RevlogReviewKind getRevlogKind() const;
  SchedulingStates nextStates(const StateContext& context) const;
  */

private:
  CardType cardType_;
  NewState newState_;
  LearnState learnState_;
  ReviewState reviewState_;
  RelearnState relearnState_;
};

}
