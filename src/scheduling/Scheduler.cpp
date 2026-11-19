#include <zikron/scheduling/Scheduler.hpp>
#include <zikron/scheduling/SchedulingState.hpp>

namespace zikron::scheduling {

SchedulingState Scheduler::review(const SchedulingState& current, CardRating rating, TimestampSecs now) const {
  // TODO: Implement FSRS scheduling and state transitions.
  return current;
}

}
