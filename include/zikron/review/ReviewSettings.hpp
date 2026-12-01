#pragma once

import std;

namespace zikron::review {

inline constexpr std::array<std::chrono::seconds, 2> DEFAULT_LEARNING_STEPS{
  std::chrono::minutes{1}, std::chrono::minutes{10}
};
inline constexpr std::chrono::minutes DEFAULT_LEARN_AHEAD_LIMIT{20};
inline constexpr std::chrono::seconds MIN_REVIEW_INTERVAL{std::chrono::days{1}};

}
