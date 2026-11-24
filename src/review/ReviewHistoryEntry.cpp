#include <zikron/review/ReviewHistoryEntry.hpp>

namespace zikron::review {

ReviewHistoryEntry::ReviewHistoryEntry(const Uuid cardId, const TimestampSecs reviewDate, const Grade grade)
  : id_{Uuid::generateV4()}
  , cardId_{cardId}
  , reviewDate_{reviewDate}
  , grade_{grade}
{}

}
