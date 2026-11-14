#pragma once

#include <zikron/Uuid.hpp>
#include <zikron/scheduling/SchedulingState.hpp>

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::cards {

class Card {
public:
  Card(int deckId);

  Uuid getId() const noexcept;
  int getDeckId() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  const scheduling::SchedulingState& getSchedulingState() const noexcept;
  std::optional<scheduling::FsrsMemoryState> getMemoryState() const;
  void setDeckId(const int deckId);
  void setDateModified(const TimestampSecs timestamp);
  void setSchedulingState(const scheduling::SchedulingState& state);

private:
  Uuid id_;
  int deckId_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
  scheduling::SchedulingState schedulingState_;
};

}
