#include <zikron/cards/Card.hpp>

using Clock = std::chrono::system_clock;

namespace zikron::cards {

Card::Card(std::int64_t deckId)
  : id_{Uuid::generateV4()}
  , deckId_{deckId}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
  , schedulingState_{scheduling::NewState{}}
{}

zikron::Uuid Card::getId() const noexcept {
  return id_;
}

std::int64_t Card::getDeckId() const noexcept {
  return deckId_;
}

TimestampSecs Card::getDateCreated() const noexcept {
  return dateCreated_;
}

TimestampSecs Card::getDateModified() const noexcept {
  return dateModified_;
}

const zikron::scheduling::SchedulingState& Card::getSchedulingState() const noexcept {
  return schedulingState_;
}

std::optional<zikron::scheduling::FsrsMemoryState> Card::getMemoryState() const {
  return schedulingState_.getMemoryState();
}

void Card::setDeckId(const std::int64_t deckId) {
  deckId_ = deckId;
}

void Card::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}

void Card::setSchedulingState(const scheduling::SchedulingState& state) {
  schedulingState_ = state;
}

}
