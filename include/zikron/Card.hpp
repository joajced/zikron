#pragma once

import std;

namespace zikron {

using TimestampSecs = std::chrono::sys_seconds;

class Card {
public:
  Card();

private:
  int id_;
  int deckId_;
  int cardType_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
};

}
