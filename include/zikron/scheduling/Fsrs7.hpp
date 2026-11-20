#pragma once

// TODO: Evaluate replacing import std by traditional headers to maximize compatibility

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::scheduling {

inline constexpr double INIT_S_MAX{100.0};

inline constexpr double S_MIN{0.0001};
inline constexpr double S_MAX{36500.0};
inline constexpr double D_MIN{1.0};
inline constexpr double D_MAX{10.0};

inline constexpr std::array DEFAULT_PARAMETERS{
  0.1104, 2.2395, 3.9221, 11.7841, 6.1686, 0.6457, 3.6807, 1.9795, 0.0, 1.3826,
  0.7024, 0.5999, 0.8146, 0.6398, 1.0, 1.3207, 0.6707, 3.8668, 0.4416, 0.0934,
  1.8631, 0.6162, 1.0869, 0.1567, 0.0801, 0.2421, 0.9464, 0.1433, 0.7145, 0.0,
  0.5667, 0.3734, 0.5333, 0.3048
};

inline constexpr double MIN_T{1.0 / 86400.0}; // One second in days
inline constexpr double DR_MIN{0.0001};
inline constexpr double DR_MAX{0.9999};

enum class Grade : std::uint32_t {
  Again = 1,
  Hard  = 2,
  Good  = 3,
  Easy  = 4
};

struct MemoryState {
  double s_long;
  double s_short;
  double d;
};

struct FsrsReview {
  Grade rating;
  double deltaT;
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
  double interval; // Fractional days from the review, before scheduler policies.
};

class Fsrs7 {
public:
  explicit Fsrs7(const std::array<double, 34>& params = DEFAULT_PARAMETERS, double dr = 0.9);

  MemoryState initialState(Grade g) const;
  MemoryState nextState(MemoryState state, double elapsedDays, Grade g) const;
  ReviewResult review(std::optional<MemoryState> state, double elapsedDays, Grade g) const;
  double calculateRetrievability(MemoryState state, double elapsedDays) const;
  // Solve R(interval, state) = desired retention without changing state.
  double calculateInterval(MemoryState state) const;
  // Convenience for an existing card when only the interval is needed.
  double calculateInterval(MemoryState state, double elapsedDays, Grade g) const;

private:
  CurveParameters prepareCurve(MemoryState state) const;
  double updateStability(double stability, double d, double r, Grade g, std::size_t offset) const;
  double initStabilityLong(Grade g) const;
  static double initStabilityShort(double s_long);
  double initDifficulty(Grade g) const;
  double updateDifficulty(double d, double r, Grade g) const;

  std::array<double, 34> params_;
  double dr_;
};

}
