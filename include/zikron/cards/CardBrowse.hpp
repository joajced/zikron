#pragma once

#include <zikron/cards/Card.hpp>

namespace zikron::cards {

struct BrowseQuery {
  std::optional<std::int64_t> deckId;
  std::optional<std::int64_t> cardTypeId;
  std::optional<std::string> tag;
  bool untagged{false};
  std::optional<review::ReviewPhase> reviewPhase;
  std::string sort{"sortField"};
  bool descending{false};
  std::int64_t page{0};
};

struct CardSummary {
  Uuid id;
  std::string sortField;
  std::string answer;
  std::optional<TimestampSecs> dueDate;
  TimestampSecs dateModified;
};

struct CardPage {
  std::vector<CardSummary> items;
  std::int64_t total;
};

}
