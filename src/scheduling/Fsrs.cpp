#include <zikron/scheduling/Fsrs.hpp>

namespace zikron::scheduling {
namespace {

void prepareFast(std::array<float, 34> weights, float s) {

}

void fastComponent(float t, CurveParameters params) {

}

CurveParameters prepareCurve(std::array<float, 34> weights, MemoryState state) {
  // TODO: Implement
  return 0.0f;
}

float computeCurve(float t, CurveParameters params) {
  // TODO: Implement
  return 0.0f;
}

}

Fsrs::Fsrs(std::array<float, 34> weights)
  : weights_{weights}
  , logSMax_{std::log(S_MAX)}
{}

float Fsrs::initStability(CardRating cardRating) const {
  return std::clamp(weights_.at(static_cast<std::uint32_t>(cardRating) - 1), S_MIN, S_MAX);
}

float Fsrs::initDifficulty(CardRating cardRating) const {
  return weights_.at(4) - std::exp(weights_.at(5) * (static_cast<std::uint32_t>(cardRating) - 1)) + 1;
}

void Fsrs::curve(float t, MemoryState state) {
  return computeCurve(t, prepareCurve(weights_, state));
}

float Fsrs::nextInterval(MemoryState state, float desiredRetention) {
  if (!std::isfinite(desiredRetention) ||
      desiredRetention <= 0.0f ||
      desiredRetention >= 1.0f) {
    throw new FsrsValidationError("Desired retention rate should be in the range (0,1)");
  }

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

  // TODO: Stuff

  return (low + high) / 2;
}

float Fsrs::nextStability(float d, float s, float r) {
  // TODO: Implement
  return 0.0f;
}

MemoryState Fsrs::nextState(MemoryState state, std::uint32_t elapsedDays, CardRating rating, float r) {
  // TODO: Implement
  return MemoryState{.stability = 0.0f, .difficulty = 0.0f, .stabilityFast = 0.0f};
}

}
