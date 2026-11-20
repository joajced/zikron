#include <zikron/scheduling/Fsrs7.hpp>

namespace zikron::scheduling {
namespace {

// FSRS-7's 34-parameter model and bounds follow open-spaced-repetition/fsrs-rs:
// src/model_v7.rs and src/parameter_clipper_v7.rs. Interval inversion uses
// bounded Newton steps in log-time, with bisection as a fallback.
constexpr std::array<std::pair<float, float>, 34> parameterBounds{{
  {S_MIN, INIT_S_MAX / 2}, {S_MIN, INIT_S_MAX}, {S_MIN, INIT_S_MAX}, {S_MIN, INIT_S_MAX},
  {1, 10}, {0.001f, 4}, {0.1f, 4}, {0, 4}, {0, 1.2f}, {0.3f, 3},
  {0.01f, 1.5f}, {0.1f, 1}, {0, 3.5f}, {0, 1}, {1, 7}, {0, 4}, {0, 2},
  {0.5f, 6}, {0.001f, 1.5f}, {0.001f, 1}, {0, 5}, {0, 1}, {1, 7},
  {0.01f, 0.25f}, {0.01f, 0.95f}, {0.2f, 0.85f}, {0.5f, 0.99f},
  {0.01f, 1}, {0.1f, 1}, {0, 0.9f}, {0.1f, 1.1f}, {0, 1}, {0, 0.6f}, {0, 0.6f}
}};

void validateGrade(Grade g) {
  if (g < Grade::Again || g > Grade::Easy) {
    throw FsrsValidationError{"Grade must be Again, Hard, Good, or Easy"};
  }
}

float validateElapsedDays(float elapsedDays) {
  if (!std::isfinite(elapsedDays)) {
    throw FsrsValidationError{"Elapsed days must be finite"};
  }
  return std::max(elapsedDays, 0.0f);
}

MemoryState boundedState(MemoryState state) {
  if (!std::isfinite(state.s_long) || !std::isfinite(state.s_short) || !std::isfinite(state.d)) {
    throw FsrsValidationError{"Memory state must contain finite numbers"};
  }
  return {
    .s_long = std::clamp(state.s_long, S_MIN, S_MAX),
    .s_short = std::clamp(state.s_short, S_MIN, S_MAX),
    .d = std::clamp(state.d, D_MIN, D_MAX)
  };
}

double shortRecall(double t, const CurveParameters& curve) {
  return std::pow(1.0 + curve.fastScale * t, curve.fastDecay);
}

double computeCurveDerivative(double t, const CurveParameters& curve) {
  const double fast{curve.fastDecay * curve.fastScale
    * std::pow(1.0 + curve.fastScale * t, curve.fastDecay - 1.0)};
  const double slow{curve.decay * curve.scale
    * std::pow(1.0 + curve.scale * t, curve.decay - 1.0)};
  return (curve.weight1 * fast + curve.weight2 * slow) / curve.total * (1.0 - 2e-5);
}

double computeCurve(double t, const CurveParameters& curve) {
  const double slow{std::pow(1.0 + curve.scale * t, curve.decay)};
  const double mixed{(curve.weight1 * shortRecall(t, curve) + curve.weight2 * slow) / curve.total};
  return mixed * (1.0 - 2e-5) + 1e-5;
}

}

Fsrs7::Fsrs7(const std::array<float, 34>& params, float dr)
  : params_{params}
  , dr_{dr}
{
  if (!std::isfinite(dr_) || dr_ <= 0.0f || dr_ >= 1.0f) {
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
  const float s_long{initStabilityLong(g)};
  return {
    .s_long = s_long, .s_short = initStabilityShort(s_long),
    .d = static_cast<float>(std::clamp(initDifficulty(g), double{D_MIN}, double{D_MAX}))
  };
}

MemoryState Fsrs7::nextState(MemoryState state, float elapsedDays, const Grade g) const {
  validateGrade(g);
  state = boundedState(state);
  elapsedDays = validateElapsedDays(elapsedDays);
  const auto curve = prepareCurve(state);
  const double r{computeCurve(elapsedDays, curve)};

  /* Update both traces using the pre-review difficulty. */
  const double s_long{updateStability(state.s_long, state.d, r, g, 7)};
  double s_short{updateStability(state.s_short, state.d, shortRecall(elapsedDays, curve), g, 15)};
  if (g == Grade::Again) s_short = std::min(s_short, 0.8 * s_long);
  return {
    .s_long = static_cast<float>(s_long),
    .s_short = static_cast<float>(std::clamp(s_short, double{S_MIN}, double{S_MAX})),
    .d = updateDifficulty(state.d, r, g)
  };
}

ReviewResult Fsrs7::review(std::optional<MemoryState> state, float elapsedDays, const Grade g) const {
  validateElapsedDays(elapsedDays);
  const auto updated = state ? nextState(*state, elapsedDays, g) : initialState(g);
  return {
    .memoryState = updated,
    .interval = calculateInterval(updated)
  };
}

float Fsrs7::calculateInterval(const MemoryState state, const float elapsedDays, const Grade g) const {
  return review(state, elapsedDays, g).interval;
}

float Fsrs7::calculateRetrievability(MemoryState state, float elapsedDays) const {
  state = boundedState(state);
  elapsedDays = validateElapsedDays(elapsedDays);
  return static_cast<float>(computeCurve(elapsedDays, prepareCurve(state)));
}

float Fsrs7::calculateInterval(MemoryState state) const {
  state = boundedState(state);
  const double target{std::clamp(dr_, DR_MIN, DR_MAX)};
  if (target >= DR_MAX) return 0.0f;
  const auto curve = prepareCurve(state);

  // Match fsrs-rs: seven bounded Newton steps in u = log(t).
  const double minLogTime{std::log(double{MIN_T})};
  const double maxLogTime{std::log(double{S_MAX})};
  double logTime{std::log(std::max({state.s_long, state.s_short, MIN_T}))};
  for (int i{0}; i < 7; ++i) {
    logTime = std::clamp(logTime, minLogTime, maxLogTime);
    const double t{std::clamp(std::exp(logTime), double{MIN_T}, double{S_MAX})};
    // Chain rule: dR/du = dR/dt * t. Limit the step on nearly flat curves.
    const double derivative{std::min(computeCurveDerivative(t, curve) * t, -1e-12)};
    const double step{std::clamp((computeCurve(t, curve) - target) / derivative, -4.0, 4.0)};
    logTime -= step;
    if (!std::isfinite(logTime)) break;
  }
  if (std::isfinite(logTime)) {
    const double interval{std::clamp(std::exp(logTime), 0.0, double{S_MAX})};
    const double recall{computeCurve(interval, curve)};
    // Use the reference's acceptance tolerance; otherwise fall back to bisection.
    if (std::isfinite(recall) && std::abs(recall - target) <= 1e-3) {
      return static_cast<float>(interval);
    }
  }

  // The curve decreases as time passes. Bracket its crossing of the target.
  double low{0.0};
  double high{std::max({state.s_long, state.s_short, 1.0f})};
  while (high < S_MAX && computeCurve(high, curve) > target) {
    high = std::min(high * 2.0, double{S_MAX});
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
  return static_cast<float>(std::midpoint(low, high));
}

CurveParameters Fsrs7::prepareCurve(const MemoryState state) const {
  CurveParameters curve;
  curve.fastDecay = -std::clamp(params_.at(23) * std::pow(state.s_short, params_.at(33) - 0.3), 0.01, 0.95);
  curve.fastScale = (std::exp(std::min(std::log(params_.at(25)) / curve.fastDecay, 60.0)) - 1.0) / state.s_short;
  curve.decay = -std::clamp(double{params_.at(24)}, 0.01, 0.95);
  curve.scale = (std::pow(params_.at(26), 1.0 / curve.decay) - 1.0)
    * std::exp((state.d - 5.0) * (params_.at(32) - 0.3)) / state.s_long;
  curve.weight1 = params_.at(27) * std::pow(state.s_short, -double{params_.at(29)});
  curve.weight2 = params_.at(28) * std::pow(state.s_long, params_.at(30))
    * std::exp((state.d - 5.0) * (params_.at(31) - 0.5));
  curve.total = curve.weight1 + curve.weight2;
  return curve;
}

float Fsrs7::initStabilityLong(const Grade g) const {
  return std::clamp(params_.at(std::to_underlying(g) - 1), S_MIN, S_MAX);
}

float Fsrs7::initStabilityShort(const float s_long) {
  return std::clamp(0.8f * s_long, S_MIN, S_MAX);
}

double Fsrs7::updateStability(const double stability, const double d, const double r,
                            const Grade g, const std::size_t offset) const {
  /* Case A: Lapse */
  const double lapse{std::min(stability, params_.at(offset + 3)
    * (std::pow(stability + 1.0, params_.at(offset + 4)) - 1.0)
    * std::exp((1.0 - r) * params_.at(offset + 5)))};
  double updated{lapse};
  if (g != Grade::Again) {
    /* Case B: Success; the same equation is used with each trace's weights. */
    const double hard{g == Grade::Hard ? params_.at(offset + 6) : 1.0};
    const double easy{g == Grade::Easy ? params_.at(offset + 7) : 1.0};
    const double increase{1.0 + std::exp(params_.at(offset) - 1.5) * (11.0 - d)
      * std::pow(stability, -double{params_.at(offset + 1)})
      * (std::exp((1.0 - r) * params_.at(offset + 2)) - 1.0) * hard * easy};
    updated = std::max(lapse, stability * increase);
  }
  return std::clamp(updated, double{S_MIN}, double{S_MAX});
}

double Fsrs7::initDifficulty(const Grade g) const {
  // Keep the raw value for mean reversion; clamp only the resulting state.
  const double grade{static_cast<double>(std::to_underlying(g))};
  return params_.at(4) - std::exp(params_.at(5) * (grade - 1.0)) + 1.0;
}

float Fsrs7::updateDifficulty(const float d, const double r, const Grade g) const {
  const double grade{static_cast<double>(std::to_underlying(g))};
  const double lapseFactor{g == Grade::Again ? r + 0.1 : 1.0};
  const double change{-params_.at(6) * (grade - 3.0) * ((10.0 - d) / 9.0) * lapseFactor};
  return static_cast<float>(std::clamp(0.01 * initDifficulty(Grade::Easy)
    + 0.99 * (d + change), double{D_MIN}, double{D_MAX}));
}

}
