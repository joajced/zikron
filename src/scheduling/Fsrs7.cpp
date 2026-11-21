#include <zikron/scheduling/Fsrs7.hpp>

namespace zikron::scheduling {
namespace {

// FSRS-7's 34-parameter model and bounds follow open-spaced-repetition/fsrs-rs:
// src/model_v7.rs and src/parameter_clipper_v7.rs. Interval inversion uses
// bounded Newton steps in log-time, with bisection as a fallback.
constexpr std::array<std::pair<double, double>, 34> parameterBounds{{
  {S_MIN, INIT_S_MAX / 2}, {S_MIN, INIT_S_MAX}, {S_MIN, INIT_S_MAX}, {S_MIN, INIT_S_MAX},
  {1, 10}, {0.001, 4}, {0.1, 4}, {0, 4}, {0, 1.2}, {0.3, 3},
  {0.01, 1.5}, {0.1, 1}, {0, 3.5}, {0, 1}, {1, 7}, {0, 4}, {0, 2},
  {0.5, 6}, {0.001, 1.5}, {0.001, 1}, {0, 5}, {0, 1}, {1, 7},
  {0.01, 0.25}, {0.01, 0.95}, {0.2, 0.85}, {0.5, 0.99},
  {0.01, 1}, {0.1, 1}, {0, 0.9}, {0.1, 1.1}, {0, 1}, {0, 0.6}, {0, 0.6}
}};

/**
 * @brief Prepared coefficients of the two-component forgetting curve.
 */
struct CurveParameters {
  double fastDecay;
  double fastScale;
  double decay;
  double scale;
  double weight1;
  double weight2;
  double total;
};

CurveParameters prepareCurve(const MemoryState state, const std::array<double, 34>& params) {
  CurveParameters curve;
  curve.fastDecay = -std::clamp(params.at(23) * std::pow(state.s_short, params.at(33) - 0.3), 0.01, 0.95);
  curve.fastScale = (std::exp(std::min(std::log(params.at(25)) / curve.fastDecay, 60.0)) - 1.0) / state.s_short;
  curve.decay = -std::clamp(params.at(24), 0.01, 0.95);
  curve.scale = (std::pow(params.at(26), 1.0 / curve.decay) - 1.0)
    * std::exp((state.d - 5.0) * (params.at(32) - 0.3)) / state.s_long;
  curve.weight1 = params.at(27) * std::pow(state.s_short, -params.at(29));
  curve.weight2 = params.at(28) * std::pow(state.s_long, params.at(30))
    * std::exp((state.d - 5.0) * (params.at(31) - 0.5));
  curve.total = curve.weight1 + curve.weight2;
  return curve;
}

void validateGrade(const Grade g) {
  if (g < Grade::Again || g > Grade::Easy) {
    throw FsrsValidationError{"Grade must be Again, Hard, Good, or Easy"};
  }
}

double validateElapsedDays(const double elapsedDays) {
  if (!std::isfinite(elapsedDays)) {
    throw FsrsValidationError{"Elapsed days must be finite"};
  }
  return std::max(elapsedDays, 0.0);
}

MemoryState boundedState(const MemoryState& state) {
  if (!std::isfinite(state.s_long) || !std::isfinite(state.s_short) || !std::isfinite(state.d)) {
    throw FsrsValidationError{"Memory state must contain finite numbers"};
  }
  return {
    .s_long = std::clamp(state.s_long, S_MIN, S_MAX),
    .s_short = std::clamp(state.s_short, S_MIN, S_MAX),
    .d = std::clamp(state.d, D_MIN, D_MAX)
  };
}

double shortRecall(const double t, const CurveParameters& curve) {
  return std::pow(1.0 + curve.fastScale * t, curve.fastDecay);
}

double computeCurveDerivative(const double t, const CurveParameters& curve) {
  const double fast{curve.fastDecay * curve.fastScale
    * std::pow(1.0 + curve.fastScale * t, curve.fastDecay - 1.0)};
  const double slow{curve.decay * curve.scale
    * std::pow(1.0 + curve.scale * t, curve.decay - 1.0)};
  return (curve.weight1 * fast + curve.weight2 * slow) / curve.total * (1.0 - 2e-5);
}

double computeCurve(const double t, const CurveParameters& curve) {
  const double slow{std::pow(1.0 + curve.scale * t, curve.decay)};
  const double mixed{(curve.weight1 * shortRecall(t, curve) + curve.weight2 * slow) / curve.total};
  return mixed * (1.0 - 2e-5) + 1e-5;
}

}

Fsrs7::Fsrs7(const std::array<double, 34>& params, double dr)
  : params_{params}
  , dr_{dr} {
  if (!std::isfinite(dr_) || dr_ <= 0.0 || dr_ >= 1.0) {
    throw FsrsValidationError{"Desired retention must be finite and in (0, 1)"};
  }
  for (std::size_t i{0}; i < params_.size(); ++i) {
    const auto [low, high] = parameterBounds.at(i);
    if (!std::isfinite(params_.at(i)) || params_.at(i) < low || params_.at(i) > high) {
      throw FsrsValidationError{"Invalid FSRS-7 parameter at index " + std::to_string(i)};
    }
  }
  if (!std::is_sorted(params_.begin(), params_.begin() + 4) || params_.at(25) > params_.at(26)) {
    throw FsrsValidationError{"FSRS-7 parameter ordering constraints are not satisfied"};
  }
}

MemoryState Fsrs7::initialState(const Grade g) const {
  validateGrade(g);
  const double s_long{initStabilityLong(g)};
  return {
    .s_long = s_long, .s_short = initStabilityShort(s_long),
    .d = std::clamp(initDifficulty(g), D_MIN, D_MAX)
  };
}

MemoryState Fsrs7::nextState(MemoryState state, double elapsedDays, const Grade g) const {
  validateGrade(g);
  state = boundedState(state);
  elapsedDays = validateElapsedDays(elapsedDays);
  const auto curve = prepareCurve(state, params_);
  const double r{computeCurve(elapsedDays, curve)};

  /* Update both traces using the pre-review difficulty. */
  const double s_long{updateStability(state.s_long, state.d, r, g, 7)};
  double s_short{updateStability(state.s_short, state.d, shortRecall(elapsedDays, curve), g, 15)};
  if (g == Grade::Again) s_short = std::min(s_short, 0.8 * s_long);
  return {
    .s_long = s_long,
    .s_short = std::clamp(s_short, S_MIN, S_MAX),
    .d = updateDifficulty(state.d, r, g)
  };
}

FsrsOutcome Fsrs7::calculateOutcome(const std::optional<MemoryState>& state, const double elapsedDays, const Grade g) const {
  validateElapsedDays(elapsedDays);
  const auto updated = state ? nextState(*state, elapsedDays, g) : initialState(g);
  return {
    .memoryState = updated,
    .interval = calculateInterval(updated)
  };
}

double Fsrs7::calculateRetrievability(MemoryState state, double elapsedDays) const {
  state = boundedState(state);
  elapsedDays = validateElapsedDays(elapsedDays);
  return computeCurve(elapsedDays, prepareCurve(state, params_));
}

double Fsrs7::calculateInterval(MemoryState state) const {
  state = boundedState(state);
  const double target{std::clamp(dr_, DR_MIN, DR_MAX)};
  if (target >= DR_MAX) return 0.0;
  const auto curve = prepareCurve(state, params_);

  // Match fsrs-rs: seven bounded Newton steps in u = log(t).
  const double minLogTime{std::log(MIN_T)};
  const double maxLogTime{std::log(S_MAX)};
  double logTime{std::log(std::max({state.s_long, state.s_short, MIN_T}))};
  for (int i{0}; i < 7; ++i) {
    logTime = std::clamp(logTime, minLogTime, maxLogTime);
    const double t{std::clamp(std::exp(logTime), MIN_T, S_MAX)};
    // Chain rule: dR/du = dR/dt * t. Limit the step on nearly flat curves.
    const double derivative{std::min(computeCurveDerivative(t, curve) * t, -1e-12)};
    const double step{std::clamp((computeCurve(t, curve) - target) / derivative, -4.0, 4.0)};
    logTime -= step;
    if (!std::isfinite(logTime)) break;
  }
  if (std::isfinite(logTime)) {
    const double interval{std::clamp(std::exp(logTime), 0.0, S_MAX)};
    const double recall{computeCurve(interval, curve)};
    // Use the reference's acceptance tolerance; otherwise fall back to bisection.
    if (std::isfinite(recall) && std::abs(recall - target) <= 1e-3) {
      return interval;
    }
  }

  // The curve decreases as time passes. Bracket its crossing of the target.
  double low{0.0};
  double high{std::max({state.s_long, state.s_short, 1.0})};
  while (high < S_MAX && computeCurve(high, curve) > target) {
    high = std::min(high * 2.0, S_MAX);
  }
  // Some retention targets are unreachable inside the supported interval range.
  if (computeCurve(high, curve) > target) return S_MAX;
  // Allow more than the reference's 50 iterations for tiny sub-second roots
  // when the fast scale approaches exp(60); stop when double precision is exhausted.
  for (int i{0}; i < 160; ++i) {
    const double middle{std::midpoint(low, high)};
    if (middle == low || middle == high) break;
    if (computeCurve(middle, curve) > target) low = middle;
    else high = middle;
  }
  return std::midpoint(low, high);
}

double Fsrs7::initStabilityLong(const Grade g) const {
  return std::clamp(params_.at(std::to_underlying(g) - 1), S_MIN, S_MAX);
}

double Fsrs7::initStabilityShort(const double s_long) const {
  return std::clamp(0.8 * s_long, S_MIN, S_MAX);
}

double Fsrs7::updateStability(const double stability, const double d, const double r, const Grade g, const std::size_t a) const {
  /* Case A: Lapse */
  const double lapse{std::min(stability, params_.at(a + 3)
    * (std::pow(stability + 1.0, params_.at(a + 4)) - 1.0)
    * std::exp((1.0 - r) * params_.at(a + 5)))};
  double updated{lapse};
  if (g != Grade::Again) {
    /* Case B: Success; the same equation is used with each trace's weights. */
    const double hard{g == Grade::Hard ? params_.at(a + 6) : 1.0};
    const double easy{g == Grade::Easy ? params_.at(a + 7) : 1.0};
    const double increase{1.0 + std::exp(params_.at(a) - 1.5) * (11.0 - d)
      * std::pow(stability, -params_.at(a + 1))
      * (std::exp((1.0 - r) * params_.at(a + 2)) - 1.0) * hard * easy};
    updated = std::max(lapse, stability * increase);
  }
  return std::clamp(updated, S_MIN, S_MAX);
}

double Fsrs7::initDifficulty(const Grade g) const {
  // Keep the raw value for mean reversion; clamp only the resulting state.
  const double grade{static_cast<double>(std::to_underlying(g))};
  return params_.at(4) - std::exp(params_.at(5) * (grade - 1.0)) + 1.0;
}

double Fsrs7::updateDifficulty(const double d, const double r, const Grade g) const {
  const double grade{static_cast<double>(std::to_underlying(g))};
  const double lapseFactor{g == Grade::Again ? r + 0.1 : 1.0};
  const double change{-params_.at(6) * (grade - 3.0) * ((10.0 - d) / 9.0) * lapseFactor};
  return std::clamp(0.01 * initDifficulty(Grade::Easy)
    + 0.99 * (d + change), D_MIN, D_MAX);
}

}
