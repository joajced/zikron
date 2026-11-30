#pragma once

import std;

namespace zikron::review {

struct DailyReviewUsage {
  std::int64_t newCards{0};
  std::int64_t reviews{0};
};

struct ReviewCounts {
  std::int64_t newCards{0};
  std::int64_t learning{0};
  std::int64_t due{0};
};

}
