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
  std::string search;
};

struct CardSummary {
  Uuid id;
  std::string sortField;
  std::string answer;
  std::string question;
  std::optional<TimestampSecs> dueDate;
  TimestampSecs dateModified;
  TimestampSecs dateCreated;
  std::string deckName;
  std::string cardTypeName;
  std::set<std::string> tags;
  review::ReviewPhase reviewPhase;
  std::optional<std::int32_t> learningStep;
  std::optional<TimestampSecs> lastReviewDate;
  std::optional<review::MemoryState> memoryState;
};

struct CardPage {
  std::vector<CardSummary> items;
  std::int64_t total;
};

}
