#pragma once

import std;

namespace zikron::scheduling {

class IntervalKind {
public:
  enum class Unit : std::uint8_t {
    SECONDS,
    DAYS
  };

  static IntervalKind inSecs(std::uint32_t seconds) noexcept;
  static IntervalKind inDays(std::uint32_t days) noexcept;

  Unit getUnit() const noexcept;
  std::uint32_t getValue() const noexcept;
  IntervalKind maybeAsDays(std::uint32_t secsUntilRollover) const noexcept;
  std::uint32_t asSeconds() const noexcept;
  std::int32_t asRevlogInterval() const noexcept;

private:
  IntervalKind(Unit unit, std::uint32_t value) noexcept;

  Unit unit_;
  std::uint32_t value_;
};

}
