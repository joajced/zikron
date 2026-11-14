#pragma once

#include <zikron/Uuid.hpp>
#include <zikron/scheduling/FsrsMemoryState.hpp>

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron {

enum class CardType : std::uint8_t {
  NEW = 0,
  LEARN = 1,
  REVIEW = 2,
  RELEARN = 3
};

class Card {
public:
  Card(int deckId);

  Uuid getId() const noexcept;
  int getDeckId() const noexcept;
  CardType getCardType() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  const std::optional<scheduling::FsrsMemoryState>& getMemoryState() const noexcept;
  void setDeckId(const int deckId);
  void setDateModified(const TimestampSecs timestamp);

private:
  Uuid id_;
  int deckId_;
  CardType cardType_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
  std::optional<zikron::scheduling::FsrsMemoryState> memoryState_;
};

}
