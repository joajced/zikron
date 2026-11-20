#include <zikron/scheduling/Fsrs7.hpp>

namespace zikron::scheduling {

Fsrs7::Fsrs7(std::array<float, 34> params, float dr)
  : params_{params}
  , dr_{dr}
{}

float Fsrs7::calculateInterval(const MemoryState state, const float t, const Grade g) const {
  float s_long{state.s_long}; // Long-term stability
  float s_short{state.s_short}; // Short-term stability
  float d{state.d}; // Difficulty
  float dr{dr_}; // Desired retention

  if (!std::isfinite(dr) ||
      dr <= 0.0f ||
      dr >= 1.0f) {
    throw new FsrsValidationError("Desired retention rate should be in the range (0,1)");
  }

  /* 1. Calculate the retrievability */

  const float r{calculateRetrievability(t, s_long, s_short, d)};

  /* 2. Update the current memory state */

  const float s_long_new{updateStabilityLong(s_long, d, r, g)};
  const float s_short_new{updateStabilityShort(s_short, d, r, g, s_long_new)}; // TODO: Change to r_short
  const float d_new{updateDifficulty(d, r, g)};

  MemoryState newState{
    .s_long = s_long_new,
    .s_short = s_short_new,
    .d = d_new
  };

  /* 3. Update the retrievability iteratively */

  return 0.0f;
}

float Fsrs7::calculateRetrievability(const float t, const float s_long, const float s_short, const float d) const {
  // Short-term component
  const float d_short{params_.at(23) * std::pow(s_short,params_.at(33) - 0.3f)};
  const float f_short{std::pow(params_.at(25), -(1 / d_short)) - 1};
  const float r_short{std::pow((1 + f_short * (t / s_short)), -d_short)};

  // Long-term component
  const float d_long{params_.at(24)};
  const float f_long{std::pow(params_.at(26), -(1 / d_long)) - 1};
  const float r_long{std::pow(1 + f_long * (t / s_long) * std::exp((params_.at(32) - 0.3f) * (d - 5)), -d_long)};

  // Component weights
  const float w_short{params_.at(27) * std::pow(s_short, -params_.at(29))};
  const float w_long{params_.at(28) * std::pow(s_long, params_.at(30)) * std::exp((params_.at(31) - 0.5f) * (d - 5))};

  const float r{(w_short * r_short + w_long * r_long) / (w_short + w_long)};
  return r;
}

float Fsrs7::initStabilityLong(const Grade g) const {
  const auto g_int{std::to_underlying(g)};
  return params_.at(g_int - 1);
}

float Fsrs7::updateStabilityLong(const float s_long, const float d, const float r, const Grade g) const {
  constexpr float a{7};

  /* Case A: Lapse */

  if (g == Grade::Again) {
    const float s_fail{
      params_.at(a + 3) *
      (std::pow(s_long + 1, params_.at(a + 4)) - 1) *
      std::exp((1 - r) * params_.at(a + 5))
    };

    return std::min(s_long, s_fail);
  }

  /* Case B: Success */

  // Rating multipliers
  const float h{g == Grade::Hard ? params_.at(a + 6) : 1};
  const float e{g == Grade::Easy ? params_.at(a + 7) : 1};

  const float s_inc{
    1 + std::exp(params_.at(a) - 1.5f) *
    (11 - d) * std::pow(s_long, -params_.at(a + 1)) *
    (std::exp((1 - r) * params_.at(a + 2)) - 1) *
    h * e
  };

  return s_long * s_inc;
}

float Fsrs7::initStabilityShort(const float s_long) const {
  return 0.8f * s_long;
}

float Fsrs7::updateStabilityShort(const float s_short, const float d, const float r_short, const Grade g, const float s_long_new) const {
  constexpr float a{15};

  /* Case A: Lapse */

  if (g == Grade::Again) {
    const float s_fail{
      params_.at(a + 3) *
      (std::pow(s_short + 1, params_.at(a + 4)) - 1) *
      std::exp((1 - r_short) * params_.at(a + 5))
    };

    return std::min(s_short, s_fail);
  }

  /* Case B: Success */

  // Rating multipliers
  const float h{g == Grade::Hard ? params_.at(a + 6) : 1};
  const float e{g == Grade::Easy ? params_.at(a + 7) : 1};

  const float s_inc{
    1 + std::exp(params_.at(a) - 1.5f) *
    (11 - d) * std::pow(s_short, -params_.at(a + 1)) *
    (std::exp((1 - r_short) * params_.at(a + 2)) - 1) *
    h * e
  };

  const float s_short_new {s_short * s_inc};
  return std::min(s_short_new, 0.8f * s_long_new);
}

float Fsrs7::initDifficulty(const Grade g) const {
  const auto g_int{std::to_underlying(g)};
  return std::clamp(params_.at(4) - std::exp(params_.at(5) * (g_int - 1)), 1.0f, 10.0f);
}

float Fsrs7::updateDifficulty(const float d, const float r, const Grade g) const {
  const float l{g == Grade::Again ? r + 0.1f : 1};
  const auto g_int{std::to_underlying(g)};
  const float delta_d{
    -params_.at(6) *
    (g_int - 3) *
    ((10 - d) / 9) * l
  };

  return std::clamp(0.01f * initDifficulty(Grade::Easy) + 0.99f * (d + delta_d), 1.0f, 10.0f);
}

}
