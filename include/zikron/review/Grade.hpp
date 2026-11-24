#pragma once

import std;

namespace zikron::review {

enum class Grade : std::uint32_t {
  Again = 1,
  Hard  = 2,
  Good  = 3,
  Easy  = 4
};

}
