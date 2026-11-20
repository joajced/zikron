#include <zikron/scheduling/Fsrs7.hpp>

namespace zikron::scheduling {

Fsrs7::Fsrs7(std::array<float, 34> params, float dr)
  : params_{params}
  , dr_{dr}
{}

/*
float Fsrs7::initStability(CardRating cardRating) const {
  return std::clamp(weights_.at(static_cast<std::uint32_t>(cardRating) - 1), S_MIN, S_MAX);
}

float Fsrs7::initDifficulty(CardRating cardRating) const {
  return weights_.at(4) - std::exp(weights_.at(5) * (static_cast<std::uint32_t>(cardRating) - 1)) + 1;
}

void Fsrs7::curve(float t, MemoryState state) {
  return computeCurve(t, prepareCurve(weights_, state));
}
*/

float Fsrs7::calculateInterval(MemoryState state, float dr) {
  if (!std::isfinite(dr) ||
      dr <= 0.0f ||
      dr >= 1.0f) {
    throw new FsrsValidationError("Desired retention rate should be in the range (0,1)");
  }

  /*
  const float target{std::clamp(desiredRetention, DR_MIN, DR_MAX)};
  if (target >= DR_MAX) return 0.0f;

  const float s{std::clamp(state.stability, S_MIN, S_MAX)};
  const float sFast{std::clamp(state.stabilityFast, S_FAST_MIN, S_Fast_MAX)};
  const float maxStability{std::max(s, sFast)};
  const CurveParameters params{prepareCurve(weights_, state)};
  float logT{std::log(maxStability)};
  for (int i{0}; i < 7; ++i) {
    logT = std::clamp(logT, LOG_MIN_T, S_MAX);
    const float t{std::clamp(std::exp(logT), MIN_T, S_MAX)};
    // TODO: Stuff
  }

  const float interval{std::clamp(std::exp(logT), 0.0f, S_MAX)};

  if (std::abs(computeCurve(interval, params))) {
    return interval;
  }

  float low{0.0f};
  float high{std::min(std::max(maxStability, 1.0f), S_MAX)};
  */

  return 0.0f;
}

/*
float Fsrs7::nextStability(float d, float s, float r) {
  // TODO: Implement
  return 0.0f;
}

MemoryState Fsrs7::nextState(MemoryState state, std::uint32_t elapsedDays, CardRating rating, float r) {
  // TODO: Implement
  return MemoryState{.stability = 0.0f, .difficulty = 0.0f, .stabilityFast = 0.0f};
}
*/

}
