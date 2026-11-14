#pragma once

import std;

namespace zikron::storage {
class DeckRepository;
}

namespace zikron::decks {

using TimestampSecs = std::chrono::sys_seconds;

class Deck {
public:
  explicit Deck(std::string name = {});

  std::int64_t getId() const noexcept;
  const std::string& getName() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  void setName(std::string name);
  void setDateModified(const TimestampSecs timestamp);

private:
  friend class zikron::storage::DeckRepository;

  std::int64_t id_{0}; // Assigned by the database on first save.
  std::string name_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
};

}
