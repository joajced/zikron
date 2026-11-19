#pragma once

namespace zikron::scheduling {

/**
 * @brief Stores a list of reviews for a card, in chronological order.
 */
class FsrsItem {
  std::vector<FsrsReview> reviews;
};

}
