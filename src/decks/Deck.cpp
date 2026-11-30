#include <json/json.h>
#include <zikron/decks/Deck.hpp>
#include "EmojiManifest.hpp"

using Clock = std::chrono::system_clock;

namespace zikron::decks {
namespace {

const Json::Value& supportedEmojis() {
  static const auto manifest = [] {
    Json::Value value;
    Json::Reader reader;
    if (!reader.parse(emojiManifest, value) || !value.isObject()) {
      throw std::runtime_error{"Invalid bundled emoji catalogue"};
    }
    return value;
  }();
  return manifest;
}

std::string validateIcon(std::string icon) {
  if (!icon.empty() && !supportedEmojis().isMember(icon)) {
    throw std::invalid_argument{"Deck icon must be a single supported emoji of at most 10 code points"};
  }
  return icon;
}

}

Deck::Deck(std::string name, std::string icon)
  : id_{0}
  , name_{std::move(name)}
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
  , icon_{validateIcon(std::move(icon))}
{}

Deck::Deck(std::int64_t id, std::string name, TimestampSecs dateCreated, TimestampSecs dateModified, std::string icon)
  : id_{id}
  , name_{std::move(name)}
  , dateCreated_{dateCreated}
  , dateModified_{dateModified}
  , icon_{validateIcon(std::move(icon))}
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

const std::string& Deck::getIcon() const noexcept {
  return icon_;
}

void Deck::setIcon(std::string icon) {
  icon_ = validateIcon(std::move(icon));
  dateModified_ = std::chrono::floor<std::chrono::seconds>(Clock::now());
}

void Deck::setName(std::string name) {
  name_ = std::move(name);
  dateModified_ = std::chrono::floor<std::chrono::seconds>(Clock::now());
}

void Deck::setDateModified(const TimestampSecs timestamp) {
  dateModified_ = timestamp;
}

}
