#include <zikron/cards/Card.hpp>

using Clock = std::chrono::system_clock;

namespace zikron::cards {

Card::Card(std::int64_t deckId, std::int64_t cardTypeId)
  : id_{Uuid::generateV4()}
  , deckId_{deckId}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
  , cardTypeId_{cardTypeId}
  , reviewPhase_{review::ReviewPhase::New}
{}

Card::Card(Uuid id, std::int64_t deckId, std::int64_t cardTypeId,
           TimestampSecs dateCreated, TimestampSecs dateModified)
  : id_{id}
  , deckId_{deckId}
  , dateCreated_{dateCreated}
  , dateModified_{dateModified}
  , cardTypeId_{cardTypeId}
  , reviewPhase_{review::ReviewPhase::New}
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

const std::string& Card::getSortField() const noexcept {
  return sortField_;
}

void Card::setSortField(std::string value) {
  sortField_ = std::move(value);
}

review::ReviewPhase Card::getReviewPhase() const noexcept {
  return reviewPhase_;
}

void Card::setReviewPhase(const review::ReviewPhase phase) {
  if (phase < review::ReviewPhase::New || phase > review::ReviewPhase::Review) {
    throw std::invalid_argument{"Invalid review phase"};
  }
  reviewPhase_ = phase;
  if (phase == review::ReviewPhase::Learning) {
    if (!learningStep_) learningStep_ = 0;
  } else {
    learningStep_.reset();
  }
}

std::optional<std::int32_t> Card::getLearningStep() const noexcept {
  return learningStep_;
}

void Card::setLearningStep(std::int32_t step) {
  if (reviewPhase_ != review::ReviewPhase::Learning || step < 0) {
    throw std::invalid_argument{"Learning step must be nonnegative and belong to a Learning card"};
  }
  learningStep_ = step;
}

std::optional<review::MemoryState> Card::getMemoryState() const noexcept {
  return memoryState_;
}

void Card::setMemoryState(std::optional<review::MemoryState> memoryState) {
  memoryState_ = memoryState;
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

void Card::setDueDate(const TimestampSecs dueDate) {
  dueDate_ = dueDate;
}

void Card::setLastReviewDate(const TimestampSecs lastReviewDate) {
  lastReviewDate_ = lastReviewDate;
}

}
