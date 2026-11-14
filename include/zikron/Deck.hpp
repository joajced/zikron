#pragma once

import std;

namespace zikron {

using TimestampSecs = std::chrono::sys_seconds;

class Deck {
public:
  Deck();

private:
  int id_;
  std::string name_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
};

}
