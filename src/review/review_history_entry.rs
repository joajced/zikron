use std::time::SystemTime;
use uuid::Uuid;

#[derive(Copy, Clone)]
pub enum ReviewPhase
{
  New = 0,
  Learning = 1,
  Review = 2,
}

pub struct ReviewHistoryEntry
{
  id: Uuid,
  card_id: Uuid,
  date: SystemTime,
  previous_phase: ReviewPhase,
  completed_phase: Option<ReviewPhase>,
}
