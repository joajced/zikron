#include <utf8proc.h>
#include <zikron/decks/Deck.hpp>

using Clock = std::chrono::system_clock;

namespace zikron::decks {
namespace {

constexpr std::size_t maxIconCodePoints = 10;

bool isSingleVisibleGrapheme(std::string_view text) {
  if (text.size() > 4 * maxIconCodePoints) return false;

  utf8proc_int32_t previous{};
  utf8proc_int32_t graphemeState{};
  std::size_t codePointCount{};
  bool hasVisibleCharacter = false;
  while (!text.empty()) {
    utf8proc_int32_t current{};
    const auto length = utf8proc_iterate(
      reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
      static_cast<utf8proc_ssize_t>(text.size()), &current);
    if (length <= 0 || current == 0 || ++codePointCount > maxIconCodePoints) return false;
    if (codePointCount > 1 && utf8proc_grapheme_break_stateful(previous, current, &graphemeState)) {
      return false;
    }

    hasVisibleCharacter = hasVisibleCharacter ||
      (utf8proc_charwidth(current) > 0 && utf8proc_category(current) != UTF8PROC_CATEGORY_ZS);
    previous = current;
    text.remove_prefix(static_cast<std::size_t>(length));
  }
  return hasVisibleCharacter;
}

std::string validateIcon(std::string icon) {
  if (!icon.empty() && !isSingleVisibleGrapheme(icon)) {
    throw std::invalid_argument{"Enter a single visible character or emoji of at most 10 Unicode code points."};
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
  , deckOptionsGroupId_{0}
{}

Deck::Deck(std::int64_t id, std::string name, TimestampSecs dateCreated, TimestampSecs dateModified, std::string icon, std::int64_t deckOptionsGroupId)
  : id_{id}
  , name_{std::move(name)}
  , dateCreated_{dateCreated}
  , dateModified_{dateModified}
  , icon_{validateIcon(std::move(icon))}
  , deckOptionsGroupId_{deckOptionsGroupId}
{}

std::int64_t Deck::getId() const noexcept {
  return id_;
}

std::int64_t Deck::getDeckOptionsGroupId() const noexcept {
  return deckOptionsGroupId_;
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
