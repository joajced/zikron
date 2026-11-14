#include <zikron/Card.hpp>

using Clock = std::chrono::system_clock;

zikron::Card::Card(int deckId)
  : id_{Uuid::generateV4()}
  , deckId_{deckId}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
  , schedulingState_{scheduling::NewState{}}
{}

zikron::Uuid zikron::Card::getId() const noexcept {
  return id_;
}

int zikron::Card::getDeckId() const noexcept {
  return deckId_;
}

TimestampSecs zikron::Card::getDateCreated() const noexcept {
  return dateCreated_;
}

TimestampSecs zikron::Card::getDateModified() const noexcept {
  return dateModified_;
}

const zikron::scheduling::SchedulingState& zikron::Card::getSchedulingState() const noexcept {
  return schedulingState_;
}

std::optional<zikron::scheduling::FsrsMemoryState> zikron::Card::getMemoryState() const {
  return schedulingState_.getMemoryState();
}

void zikron::Card::setDeckId(const int deckId) {
  deckId_ = deckId;
}

void zikron::Card::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}

void zikron::Card::setSchedulingState(const scheduling::SchedulingState& state) {
  schedulingState_ = state;
}
