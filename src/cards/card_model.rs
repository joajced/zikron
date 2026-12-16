use crate::review::ReviewPhase;
use fsrs::MemoryState;
use std::collections::BTreeSet;
use std::collections::HashMap;
use std::string::String;
use std::time::SystemTime;
use uuid::Uuid;

pub struct Card
{
  /* Metadata */
  id: Uuid,
  deck_id: i64,
  template_id: i64,
  date_created: SystemTime,
  date_modified: SystemTime,

  /* Content */
  fields: HashMap<Uuid, String>, // global field UUID -> field content (HTML)
  tags: BTreeSet<String>,
  sort_field: String,

  /* Scheduling information */
  review_phase: ReviewPhase,
  learning_step: Option<i32>,
  memory_state: Option<MemoryState>,
  due_date: Option<SystemTime>,
  last_review_date: Option<SystemTime>,
}

impl Card
{
  pub fn new(deck_id: i64, template_id: i64) -> Self
  {
    let creation_time = SystemTime::now();
    Card
    {
      id: Uuid::new_v4(),
      deck_id,
      template_id,
      date_created: creation_time,
      date_modified: creation_time,
      fields: HashMap::new(),
      tags: BTreeSet::new(),
      sort_field: String::new(),
      review_phase: ReviewPhase::New,
      learning_step: None,
      memory_state: None,
      due_date: None,
      last_review_date: None,
    }
  }
}
