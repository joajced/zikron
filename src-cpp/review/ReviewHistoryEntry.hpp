#pragma once

#include <zikron/review/Grade.hpp>
#include <zikron/review/ReviewPhase.hpp>
#include <zikron/Uuid.hpp>

using Clock = std::chrono::system_clock;
using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::review {

class ReviewHistoryEntry {
public:
  explicit ReviewHistoryEntry(Uuid cardId, TimestampSecs reviewDate, Grade grade, ReviewPhase previousPhase,
                              std::optional<ReviewPhase> completedPhase = std::nullopt);

  Uuid getId() const noexcept;
  Uuid getCardId() const noexcept;
  TimestampSecs getReviewDate() const noexcept;
  Grade getGrade() const noexcept;
  ReviewPhase getPreviousPhase() const noexcept;
  std::optional<ReviewPhase> getCompletedPhase() const noexcept;

  void setId(Uuid id);
  void setCardId(Uuid cardId);
  void setReviewDate(TimestampSecs reviewDate);
  void setGrade(Grade grade);
  void setPreviousPhase(ReviewPhase previousPhase);
  void setCompletedPhase(std::optional<ReviewPhase> completedPhase);

private:
  Uuid id_;
  Uuid cardId_;
  TimestampSecs reviewDate_;
  Grade grade_;
  ReviewPhase previousPhase_;
  std::optional<ReviewPhase> completedPhase_;
};

}
