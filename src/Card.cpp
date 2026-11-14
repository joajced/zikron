#include <zikron/Card.hpp>

using Clock = std::chrono::system_clock;

zikron::Card::Card()
  : id_{0} // TODO: Decide logic. Auto-increment?
  , deckId_{0}
  , cardType_{0} // TODO: Enum?
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
{}

int zikron::Card::getId() const {
  return id_;
}

int zikron::Card::getDeckId() const {
  return deckId_;
}

int zikron::Card::getCardType() const {
  return cardType_;
}

TimestampSecs zikron::Card::getDateCreated() const {
  return dateCreated_;
}

TimestampSecs zikron::Card::getDateModified() const {
  return dateModified_;
}

void zikron::Card::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}
