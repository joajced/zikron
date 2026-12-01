#pragma once

#include <zikron/review/Grade.hpp>

import std;

using TimestampSecs = std::chrono::sys_seconds;

namespace zikron::review {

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
inline constexpr double DEFAULT_DESIRED_RETENTION{0.9};
inline constexpr double DR_MIN{0.0001};
inline constexpr double DR_MAX{0.9999};

struct MemoryState {
  double s_long;
  double s_short;
  double d;
};

class FsrsValidationError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

/**
 * @brief Predicted memory state and raw interval for one grade.
 */
struct FsrsOutcome {
  MemoryState memoryState;
  double interval; // Fractional days from the review, before scheduler policies.
};

/**
 * @brief Evaluates the FSRS-7 memory model using configured parameters and retention.
 *
 * The class is instantiated once per review session and is constructed using the configured
 * FSRS 7 parameters and desired retention from the options group relevant to the current deck.
 */
class Fsrs7 {
public:
  explicit Fsrs7(const std::array<double, 34>& params = DEFAULT_PARAMETERS, double dr = DEFAULT_DESIRED_RETENTION);

  /**
   * @brief Calculates the initial memory state for the first rating.
   */
  MemoryState initialState(Grade g) const;

  /**
   * @brief Calculates the state after a rating, using elapsed time in days.
   */
  MemoryState nextState(MemoryState state, double elapsedDays, Grade g) const;

  /**
   * @brief Predicts a state and interval; nullopt represents the first rating.
   */
  FsrsOutcome calculateOutcome(const std::optional<MemoryState>& state, double elapsedDays, Grade g) const;

  /**
   * @brief Calculates recall probability after the given elapsed days.
   */
  double calculateRetrievability(MemoryState state, double elapsedDays) const;

  /**
   * @brief Solves R(t, state) = desired retention, returning t in fractional days.
   */
  double calculateInterval(MemoryState state) const;

private:
  double updateStability(double stability, double d, double r, Grade g, std::size_t a) const;
  double initStabilityLong(Grade g) const;
  double initStabilityShort(double s_long) const;
  double initDifficulty(Grade g) const;
  double updateDifficulty(double d, double r, Grade g) const;

  std::array<double, 34> params_;
  double dr_;
};

}
