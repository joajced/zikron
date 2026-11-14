#pragma once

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

  int getId() const;
  int getDeckId() const;
  CardType getCardType() const;
  TimestampSecs getDateCreated() const;
  TimestampSecs getDateModified() const;
  void setDeckId(const int deckId);
  void setDateModified(const TimestampSecs timestamp);

private:
  int id_;
  int deckId_;
  CardType cardType_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
};

}
