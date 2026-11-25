#pragma once

#include <zikron/review/Grade.hpp>
#include <zikron/Uuid.hpp>

using Clock = std::chrono::system_clock;
using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::review {

class ReviewHistoryEntry {
public:
  explicit ReviewHistoryEntry(Uuid cardId, TimestampSecs reviewDate, Grade grade);

  Uuid getId() const noexcept;
  Uuid getCardId() const noexcept;
  TimestampSecs getReviewDate() const noexcept;
  Grade getGrade() const noexcept;

  void setId(Uuid id);
  void setCardId(Uuid cardId);
  void setReviewDate(TimestampSecs reviewDate);
  void setGrade(Grade grade);

private:
  Uuid id_;
  Uuid cardId_;
  TimestampSecs reviewDate_;
  Grade grade_;
};

}
