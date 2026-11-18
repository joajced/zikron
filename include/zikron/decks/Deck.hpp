#pragma once

import std;

namespace zikron::decks {

using TimestampSecs = std::chrono::sys_seconds;

class Deck {
public:
  explicit Deck(std::string name = {});
  Deck(std::int64_t id, std::string name, TimestampSecs dateCreated, TimestampSecs dateModified);

  std::int64_t getId() const noexcept;
  const std::string& getName() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  void setName(std::string name);
  void setDateModified(const TimestampSecs timestamp);

private:
  std::int64_t id_; // Assigned by the database on first save.
  std::string name_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
};

}
