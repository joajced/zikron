use fsrs::MemoryState;
use std::time::SystemTime;
use uuid::Uuid;

#[derive(Copy, Clone)]
pub enum ReviewPhase
{
  New,
  Learning
  {
    step: i32,
    review_state: ReviewState,
  },
  Review
  {
    review_state: ReviewState,
  },
} // TODO: Enforce new constraints in the schema

#[derive(Copy, Clone)]
struct ReviewState
{
  last_review_date: SystemTime,
  due_date: SystemTime,
  memory_state: MemoryState,
}

pub struct ReviewHistoryEntry
{
  id: Uuid,
  card_id: Uuid,
  date: SystemTime,
  previous_phase: ReviewPhase,
  completed_phase: Option<ReviewPhase>,
}
