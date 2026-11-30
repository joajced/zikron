#include <zikron/review/ReviewHistoryEntry.hpp>

namespace zikron::review {

ReviewHistoryEntry::ReviewHistoryEntry(const Uuid cardId, const TimestampSecs reviewDate, const Grade grade, const ReviewPhase previousPhase)
  : id_{Uuid::generateV4()}
  , cardId_{cardId}
  , reviewDate_{reviewDate}
  , grade_{grade}
  , previousPhase_{previousPhase}
{}

Uuid ReviewHistoryEntry::getId() const noexcept {
  return id_;
}

Uuid ReviewHistoryEntry::getCardId() const noexcept {
  return cardId_;
}

TimestampSecs ReviewHistoryEntry::getReviewDate() const noexcept {
  return reviewDate_;
}

Grade ReviewHistoryEntry::getGrade() const noexcept {
  return grade_;
}

ReviewPhase ReviewHistoryEntry::getPreviousPhase() const noexcept {
  return previousPhase_;
}

void ReviewHistoryEntry::setId(const Uuid id) {
  id_ = id;
}

void ReviewHistoryEntry::setCardId(const Uuid cardId) {
  cardId_ = cardId;
}

void ReviewHistoryEntry::setReviewDate(const TimestampSecs reviewDate) {
  reviewDate_ = reviewDate;
}

void ReviewHistoryEntry::setGrade(const Grade grade) {
  grade_ = grade;
}

void ReviewHistoryEntry::setPreviousPhase(const ReviewPhase previousPhase) {
  previousPhase_ = previousPhase;
}

}
