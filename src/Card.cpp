#include <zikron/Card.hpp>

using Clock = std::chrono::system_clock;

zikron::Card::Card(int deckId)
  : id_{0} // TODO: Decide logic. Auto-increment?
  , deckId_{deckId}
  , cardType_{zikron::CardType::NEW}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
{}

int zikron::Card::getId() const noexcept {
  return id_;
}

int zikron::Card::getDeckId() const noexcept {
  return deckId_;
}

zikron::CardType zikron::Card::getCardType() const noexcept {
  return cardType_;
}

TimestampSecs zikron::Card::getDateCreated() const noexcept {
  return dateCreated_;
}

TimestampSecs zikron::Card::getDateModified() const noexcept {
  return dateModified_;
}

const std::optional<zikron::scheduling::FsrsMemoryState>& zikron::Card::getMemoryState() const noexcept {
  return memoryState_;
}

void zikron::Card::setDeckId(const int deckId) {
  deckId_ = deckId;
}

void zikron::Card::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}
