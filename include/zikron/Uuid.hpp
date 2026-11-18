#pragma once

import std;

namespace zikron {

class Uuid {
public:
  static Uuid generateV4();
  static Uuid fromString(std::string_view text);

  std::string toString() const;
  bool operator==(const Uuid& other) const noexcept = default;
  std::strong_ordering operator<=>(const Uuid& other) const noexcept = default;

private:
  explicit Uuid(const std::array<std::uint8_t, 16>& bytes);

  std::array<std::uint8_t, 16> bytes_;
};

}
