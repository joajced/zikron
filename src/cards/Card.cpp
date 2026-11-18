#include <zikron/cards/Card.hpp>

using Clock = std::chrono::system_clock;

namespace zikron::cards {

Card::Card(std::int64_t deckId, std::int64_t cardTypeId)
  : id_{Uuid::generateV4()}
  , deckId_{deckId}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
  , cardTypeId_{cardTypeId}
  , schedulingState_{scheduling::NewState{}}
{}

Card::Card(Uuid id, std::int64_t deckId, std::int64_t cardTypeId,
           TimestampSecs dateCreated, TimestampSecs dateModified)
  : id_{id}
  , deckId_{deckId}
  , dateCreated_{dateCreated}
  , dateModified_{dateModified}
  , cardTypeId_{cardTypeId}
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

std::int64_t Card::getCardTypeId() const noexcept {
  return cardTypeId_;
}

const std::map<Uuid, std::string>& Card::getFields() const noexcept {
  return fields_;
}

const std::set<std::string>& Card::getTags() const noexcept {
  return tags_;
}

const scheduling::SchedulingState& Card::getSchedulingState() const noexcept {
  return schedulingState_;
}

std::optional<TimestampSecs> Card::getDueDate() const noexcept {
  return dueDate_;
}

std::optional<TimestampSecs> Card::getLastReviewDate() const noexcept {
  return lastReviewDate_;
}

void Card::setDeckId(const std::int64_t deckId) {
  deckId_ = deckId;
}

void Card::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}

void Card::setCardTypeId(const std::int64_t cardTypeId) {
  cardTypeId_ = cardTypeId;
}

void Card::setFields(std::map<Uuid, std::string> fields) {
  fields_ = std::move(fields);
}

void Card::setTags(std::set<std::string> tags) {
  tags_ = std::move(tags);
}

void Card::setSchedulingState(const scheduling::SchedulingState& schedulingState) {
  schedulingState_ = schedulingState;
}

void Card::setDueDate(const TimestampSecs dueDate) {
  dueDate_ = dueDate;
}

void Card::setLastReviewDate(const TimestampSecs lastReviewDate) {
  lastReviewDate_ = lastReviewDate;
}

}
