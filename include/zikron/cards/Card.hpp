#pragma once

#include <zikron/Uuid.hpp>
#include <zikron/scheduling/SchedulingState.hpp>

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::storage {
class CardRepository;
}

namespace zikron::cards {

class Card {
public:
  Card(std::int64_t deckId, std::int64_t cardTypeId);

  Uuid getId() const noexcept;
  std::int64_t getDeckId() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  std::int64_t getCardTypeId() const noexcept;
  const std::map<Uuid, std::string>& getFields() const noexcept;
  const std::set<std::string>& getTags() const noexcept;
  const scheduling::SchedulingState& getSchedulingState() const noexcept;

  // TODO: The Card class just gets and sets the fields and tags, no questions asked.
  // The business logic is in the service layer; that's where the CardService verifies
  // what field has to be inserted, modified, deleted, etc.

  void setDeckId(const std::int64_t deckId);
  void setDateModified(const TimestampSecs timestamp);
  void setCardTypeId(const std::int64_t cardTypeId);
  void setFields(std::map<Uuid, std::string> fields);
  void setTags(std::set<std::string> tags);
  void setSchedulingState(const scheduling::SchedulingState& schedulingState);

private:
  friend class zikron::storage::CardRepository;

  Card(Uuid id, std::int64_t deckId, std::int64_t cardTypeId,
       TimestampSecs dateCreated, TimestampSecs dateModified);

  /* Metadata */
  Uuid id_;
  std::int64_t deckId_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
  std::int64_t cardTypeId_;

  /* Content */
  std::map<Uuid, std::string> fields_; // global field UUID -> field content (HTML)
  std::set<std::string> tags_;

  /* Scheduling information */
  scheduling::SchedulingState schedulingState_;
};

}
