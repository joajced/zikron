#pragma once

import std;

namespace zikron::decks {

using TimestampSecs = std::chrono::sys_seconds;

class Deck {
public:
  explicit Deck(std::string name = {}, std::string icon = {});
  Deck(std::int64_t id, std::string name, TimestampSecs dateCreated, TimestampSecs dateModified, std::string icon, std::int64_t deckOptionsGroupId);

  std::int64_t getId() const noexcept;
  std::int64_t getDeckOptionsGroupId() const noexcept;
  const std::string& getName() const noexcept;
  TimestampSecs getDateCreated() const noexcept;
  TimestampSecs getDateModified() const noexcept;
  const std::string& getIcon() const noexcept;

  void setName(std::string name);
  void setIcon(std::string icon);
  void setDateModified(TimestampSecs timestamp);

private:
  std::int64_t id_;
  std::string name_;
  TimestampSecs dateCreated_;
  TimestampSecs dateModified_;
  std::string icon_;
  std::int64_t deckOptionsGroupId_;
};

}
