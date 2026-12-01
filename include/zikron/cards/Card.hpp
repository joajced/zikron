#pragma once

#include <zikron/Uuid.hpp>
#include <zikron/review/Fsrs7.hpp>
#include <zikron/review/ReviewPhase.hpp>

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::cards {

class Card {
public:
  Card(std::int64_t deckId, std::int64_t cardTypeId);
  Card(Uuid id, std::int64_t deckId, std::int64_t cardTypeId,
       TimestampSecs dateCreated, TimestampSecs dateModified);

  Uuid getId() const noexcept;
  std::int64_t getDeckId() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  std::int64_t getCardTypeId() const noexcept;
  const std::map<Uuid, std::string>& getFields() const noexcept;
  const std::set<std::string>& getTags() const noexcept;
  const std::string& getSortField() const noexcept;
  review::ReviewPhase getReviewPhase() const noexcept;
  std::optional<std::int32_t> getLearningStep() const noexcept;
  std::optional<review::MemoryState> getMemoryState() const noexcept;
  std::optional<TimestampSecs> getDueDate() const noexcept;
  std::optional<TimestampSecs> getLastReviewDate() const noexcept;

  void setDeckId(std::int64_t deckId);
  void setDateModified(TimestampSecs timestamp);
  void setCardTypeId(std::int64_t cardTypeId);
  void setFields(std::map<Uuid, std::string> fields);
  void setTags(std::set<std::string> tags);
  void setSortField(std::string value);
  void setReviewPhase(review::ReviewPhase phase);
  void setLearningStep(std::int32_t step);
  void setMemoryState(std::optional<review::MemoryState> memoryState);
  void setDueDate(TimestampSecs dueDate);
  void setLastReviewDate(TimestampSecs lastReviewDate);

private:
  /* Metadata */
  Uuid id_;
  std::int64_t deckId_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
  std::int64_t cardTypeId_;

  /* Content */
  std::map<Uuid, std::string> fields_; // global field UUID -> field content (HTML)
  std::set<std::string> tags_;
  std::string sortField_;

  /* Scheduling information */
  review::ReviewPhase reviewPhase_;
  std::optional<std::int32_t> learningStep_;
  std::optional<review::MemoryState> memoryState_;
  std::optional<TimestampSecs> dueDate_;
  std::optional<TimestampSecs> lastReviewDate_;
};

}
