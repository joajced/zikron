#pragma once

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::scheduling {

/* constants.ts */

inline constexpr float INIT_S_MAX{100.0f};

inline constexpr float S_MIN{0.0001f};
inline constexpr float S_MAX{36500.0f};
inline constexpr float D_MIN{1.0f};
inline constexpr float D_MAX{10.0f};
inline constexpr float S_FAST_MIN{0.0001f};
inline constexpr float S_Fast_MAX{36500.0f};

// TODO: FSRS parameter bounds

inline constexpr std::array DEFAULT_PARAMETERS{
  0.1104f, 2.2395f, 3.9221f, 11.7841f, 6.1686f, 0.6457f, 3.6807f, 1.9795f, 0.0f, 1.3826f,
  0.7024f, 0.5999f, 0.8146f, 0.6398f, 1.0f, 1.3207f, 0.6707f, 3.8668f, 0.4416f, 0.0934f,
  1.8631f, 0.6162f, 1.0869f, 0.1567f, 0.0801f, 0.2421f, 0.9464f, 0.1433f, 0.7145f, 0.0f,
  0.5667f, 0.3734f, 0.5333f, 0.3048f
};

inline constexpr float MIN_T{1.0f / 86400.0f}; // One second in days
inline const float LOG_MIN_T{std::log(MIN_T)};
inline constexpr float DR_MIN{0.0001f};
inline constexpr float DR_MAX{0.9999f};

enum class CardRating : std::uint32_t {
  AGAIN = 1,
  HARD  = 2,
  GOOD  = 3,
  EASY  = 4
};

struct MemoryState {
  float stability;
  float difficulty;
  float stabilityFast;
};

struct FsrsReview {
  CardRating rating;
  float deltaT;
};

struct CurveParameters {
  fast: { decay: number; scale: number }
  decay: number
  scale: number
  weight1: number
  weight2: number
  total: number
};

class FsrsValidationError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

class Fsrs {
public:
  explicit Fsrs(std::array<float, 34> weights);

  float initStability(CardRating cardRating) const;
  float initDifficulty(CardRating cardRating) const;
  void curve(float t, MemoryState state);
  float nextInterval(MemoryState state, float desiredRetention);

private:
  float nextStability(float d, float s, float r);
  MemoryState nextState(MemoryState state, std::uint32_t elapsedDays, CardRating rating, float r);

  const std::array<float, 34> weights_;
  const float logSMax_;
};

}
