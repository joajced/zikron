#include <zikron/scheduling/Scheduler.hpp>
#include <zikron/scheduling/SchedulingState.hpp>

zikron::scheduling::SchedulingState zikron::scheduling::Scheduler::review(const SchedulingState& current, CardRating rating, TimestampSecs now) const {
  // TODO: Implement FSRS scheduling and state transitions.
  return current;
}
