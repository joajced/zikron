#pragma once

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron {

class Card {
public:
  Card();

  int getId() const;
  int getDeckId() const;
  int getCardType() const;
  TimestampSecs getDateCreated() const;
  TimestampSecs getDateModified() const;
  void setDateModified(const TimestampSecs timestamp);

private:
  int id_;
  int deckId_;
  int cardType_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
};

}
