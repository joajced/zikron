#include <zikron/Uuid.hpp>

#include <cerrno>
#include <sys/random.h>

zikron::Uuid::Uuid(const std::array<std::uint8_t, 16>& bytes)
  : bytes_{bytes}
{}

zikron::Uuid zikron::Uuid::generateV4() {
  std::array<std::uint8_t, 16> bytes{};
  std::size_t filled{0};

  // Linux's cryptographic random source; flags=0 waits for initialization.
  // Never fall back to a time seed or a userspace PRNG on failure.
  while (filled < bytes.size()) {
    const auto count = ::getrandom(bytes.data() + filled, bytes.size() - filled, 0);
    if (count < 0) {
      const int error = errno;
      if (error == EINTR) {
        continue;
      }
      throw std::system_error{error, std::generic_category(), "UUID randomness unavailable"};
    }
    if (count == 0) {
      throw std::runtime_error{"UUID randomness returned no bytes"};
    }
    filled += static_cast<std::size_t>(count);
  }

  // RFC 9562 section 5.4: version 4 and the IETF variant, leaving 122 random bits.
  bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0f) | 0x40);
  bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3f) | 0x80);
  return Uuid{bytes};
}

std::string zikron::Uuid::toString() const {
  constexpr char digits[] = "0123456789abcdef";
  std::string text;
  text.reserve(36);
  for (std::size_t index{0}; index < bytes_.size(); ++index) {
    if (index == 4 || index == 6 || index == 8 || index == 10) {
      text += '-';
    }
    text += digits[bytes_[index] >> 4];
    text += digits[bytes_[index] & 0x0f];
  }
  return text;
}
