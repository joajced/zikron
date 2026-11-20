#pragma once

// TODO: Evaluate replacing import std by traditional headers to maximize compatibility

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::scheduling {

inline constexpr float INIT_S_MAX{100.0f};

inline constexpr float S_MIN{0.0001f};
inline constexpr float S_MAX{36500.0f};
inline constexpr float D_MIN{1.0f};
inline constexpr float D_MAX{10.0f};

inline constexpr std::array DEFAULT_PARAMETERS{
  0.1104f, 2.2395f, 3.9221f, 11.7841f, 6.1686f, 0.6457f, 3.6807f, 1.9795f, 0.0f, 1.3826f,
  0.7024f, 0.5999f, 0.8146f, 0.6398f, 1.0f, 1.3207f, 0.6707f, 3.8668f, 0.4416f, 0.0934f,
  1.8631f, 0.6162f, 1.0869f, 0.1567f, 0.0801f, 0.2421f, 0.9464f, 0.1433f, 0.7145f, 0.0f,
  0.5667f, 0.3734f, 0.5333f, 0.3048f
};

inline constexpr float MIN_T{1.0f / 86400.0f}; // One second in days
inline constexpr float DR_MIN{0.0001f};
inline constexpr float DR_MAX{0.9999f};

enum class Grade : std::uint32_t {
  Again = 1,
  Hard  = 2,
  Good  = 3,
  Easy  = 4
};

struct MemoryState {
  float s_long;
  float s_short;
  float d;
};

struct FsrsReview {
  Grade rating;
  float deltaT;
};

struct CurveParameters {
  double fastDecay;
  double fastScale;
  double decay;
  double scale;
  double weight1;
  double weight2;
  double total;
};

class FsrsValidationError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

struct ReviewResult {
  MemoryState memoryState;
  float interval; // Fractional days from the review, before scheduler policies.
};

class Fsrs7 {
public:
  explicit Fsrs7(const std::array<float, 34>& params = DEFAULT_PARAMETERS, float dr = 0.9f);

  MemoryState initialState(Grade g) const;
  MemoryState nextState(MemoryState state, float elapsedDays, Grade g) const;
  // nullopt means the first review; no previous state is needed.
  ReviewResult review(std::optional<MemoryState> state, float elapsedDays, Grade g) const;
  float calculateRetrievability(MemoryState state, float elapsedDays) const;
  // Solve R(interval, state) = desired retention without changing state.
  float calculateInterval(MemoryState state) const;
  // Convenience for an existing card when only the interval is needed.
  float calculateInterval(MemoryState state, float elapsedDays, Grade g) const;

private:
  CurveParameters prepareCurve(MemoryState state) const;
  double updateStability(double stability, double d, double r, Grade g, std::size_t offset) const;
  float initStabilityLong(Grade g) const;
  static float initStabilityShort(float s_long);
  double initDifficulty(Grade g) const;
  float updateDifficulty(float d, double r, Grade g) const;

  std::array<float, 34> params_;
  float dr_;
};

}
