#include <zikron/scheduling/CardState.hpp>

zikron::scheduling::CardState::CardState(const NewState& state)
  : cardType_{CardType::NEW}
  , newState_{state}
{}

zikron::scheduling::CardState::CardState(const LearnState& state)
  : cardType_{CardType::LEARN}
  , learnState_{state}
{}

zikron::scheduling::CardState::CardState(const ReviewState& state)
  : cardType_{CardType::REVIEW}
  , reviewState_{state}
{}

zikron::scheduling::CardState::CardState(const RelearnState& state)
  : cardType_{CardType::RELEARN}
  , relearnState_{state}
{}

zikron::CardType zikron::scheduling::CardState::getCardType() const noexcept {
  return cardType_;
}

// TODO: Enable the dispatch below as the supporting types are implemented.
// This follows Anki's scheduler/states/normal.rs. Names of the missing
// types' members and methods describe their intended API.
/*
zikron::scheduling::IntervalKind zikron::scheduling::CardState::getIntervalKind() const {
  switch (cardType_) {
    case CardType::NEW:
      return newState_.getIntervalKind();
    case CardType::LEARN:
      return learnState_.getIntervalKind();
    case CardType::REVIEW:
      return reviewState_.getIntervalKind();
    case CardType::RELEARN:
      return relearnState_.getIntervalKind();
  }
  throw std::logic_error{"Unknown card type."};
}

zikron::scheduling::RevlogReviewKind zikron::scheduling::CardState::getRevlogKind() const {
  switch (cardType_) {
    case CardType::NEW:
      return newState_.getRevlogKind();
    case CardType::LEARN:
      return learnState_.getRevlogKind();
    case CardType::REVIEW:
      return reviewState_.getRevlogKind();
    case CardType::RELEARN:
      return relearnState_.getRevlogKind();
  }
  throw std::logic_error{"Unknown card type."};
}

zikron::scheduling::SchedulingStates zikron::scheduling::CardState::nextStates(
    const StateContext& context) const {
  switch (cardType_) {
    case CardType::NEW: {
      // Anki handles the first answer like a failed learning card,
      // but preserves New as the current state in the returned choices.
      LearnState learningState{};
      learningState.remainingSteps_ = context.steps_.getRemainingForFailed();
      learningState.scheduledSecs_ = 0;
      learningState.elapsedSecs_ = 0;
      learningState.memoryState_ = std::nullopt;

      auto states = learningState.nextStates(context);
      states.current_ = *this;
      return states;
    }
    case CardType::LEARN:
      return learnState_.nextStates(context);
    case CardType::REVIEW:
      return reviewState_.nextStates(context);
    case CardType::RELEARN:
      return relearnState_.nextStates(context);
  }
  throw std::logic_error{"Unknown card type."};
}

*/

std::optional<zikron::scheduling::ReviewState> zikron::scheduling::CardState::getReviewState() const {
  switch (cardType_) {
    case CardType::NEW:
    case CardType::LEARN:
      return std::nullopt;
    case CardType::REVIEW:
      return reviewState_;
    case CardType::RELEARN:
      return relearnState_.review_;
  }
  throw std::logic_error{"Unknown card type."};
}

bool zikron::scheduling::CardState::isLeech() const {
  const auto state = getReviewState();
  return state && state->leeched_;
}
