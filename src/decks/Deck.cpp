#include <zikron/decks/Deck.hpp>

using Clock = std::chrono::system_clock;

namespace zikron::decks {

Deck::Deck(std::string name)
  : id_{0}
  , name_{std::move(name)}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
{}

Deck::Deck(std::int64_t id, std::string name, TimestampSecs dateCreated, TimestampSecs dateModified)
  : id_{id}
  , name_{std::move(name)}
  , dateCreated_{dateCreated}
  , dateModified_{dateModified}
{}

std::int64_t Deck::getId() const noexcept {
  return id_;
}

const std::string& Deck::getName() const noexcept {
  return name_;
}

TimestampSecs Deck::getDateCreated() const noexcept {
  return dateCreated_;
}

TimestampSecs Deck::getDateModified() const noexcept {
  return dateModified_;
}

void Deck::setName(std::string name) {
  name_ = std::move(name);
  dateModified_ = std::chrono::floor<std::chrono::seconds>(Clock::now());
}

void Deck::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}

}
