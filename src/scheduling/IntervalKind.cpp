#include <zikron/scheduling/IntervalKind.hpp>

zikron::scheduling::IntervalKind::IntervalKind(Unit unit, std::uint32_t value) noexcept
  : unit_{unit}
  , value_{value}
{}

zikron::scheduling::IntervalKind zikron::scheduling::IntervalKind::inSecs(
    std::uint32_t seconds) noexcept {
  return IntervalKind{Unit::SECONDS, seconds};
}

zikron::scheduling::IntervalKind zikron::scheduling::IntervalKind::inDays(
    std::uint32_t days) noexcept {
  return IntervalKind{Unit::DAYS, days};
}

zikron::scheduling::IntervalKind::Unit zikron::scheduling::IntervalKind::getUnit() const noexcept {
  return unit_;
}

std::uint32_t zikron::scheduling::IntervalKind::getValue() const noexcept {
  return value_;
}

zikron::scheduling::IntervalKind zikron::scheduling::IntervalKind::maybeAsDays(
    std::uint32_t secsUntilRollover) const noexcept {
  if (unit_ == Unit::SECONDS && value_ >= secsUntilRollover) {
    // Count scheduling-day boundaries, starting at the next rollover.
    return inDays((value_ - secsUntilRollover) / 86'400 + 1);
  }
  return *this;
}

std::uint32_t zikron::scheduling::IntervalKind::asSeconds() const noexcept {
  if (unit_ == Unit::SECONDS) {
    return value_;
  }
  const auto seconds = static_cast<std::uint64_t>(value_) * 86'400;
  const auto maximum = static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max());
  return static_cast<std::uint32_t>(std::min(seconds, maximum));
}

std::int32_t zikron::scheduling::IntervalKind::asRevlogInterval() const noexcept {
  // Keep the sign reserved for the unit, including oversized day intervals.
  const auto maximum = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
  const auto value = static_cast<std::int32_t>(std::min(value_, maximum));
  return unit_ == Unit::DAYS ? value : -value;
}
