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
  sort_field: String,
  tags: BTreeSet<String>,

  /* Scheduling information */
  review_phase: ReviewPhase,
  last_review_date: Option<SystemTime>,
  due_date: Option<SystemTime>,
  memory_state: Option<MemoryState>,
  learning_step: Option<i32>,
}

impl Card
{
  pub fn new(deck_id: i64, template_id: i64) -> Self
  {
    let creation_time: SystemTime = SystemTime::now();
    Card
    {
      id: Uuid::new_v4(),
      deck_id,
      template_id,
      date_created: creation_time,
      date_modified: creation_time,
      fields: HashMap::new(),
      sort_field: String::new(),
      tags: BTreeSet::new(),
      review_phase: ReviewPhase::New,
      last_review_date: None,
      due_date: None,
      memory_state: None,
      learning_step: None,
    }
  }

  pub fn id(&self) -> Uuid
  {
    self.id
  }

  pub fn deck_id(&self) -> i64
  {
    self.deck_id
  }

  pub fn template_id(&self) -> i64
  {
    self.template_id
  }

  pub fn date_created(&self) -> SystemTime
  {
    self.date_created
  }

  pub fn date_modified(&self) -> SystemTime
  {
    self.date_modified
  }

  pub fn fields(&self) -> &HashMap<Uuid, String>
  {
    &self.fields
  }

  pub fn sort_field(&self) -> &str
  {
    &self.sort_field
  }

  pub fn tags(&self) -> &BTreeSet<String>
  {
    &self.tags
  }

  pub fn review_phase(&self) -> ReviewPhase
  {
    self.review_phase
  }

  pub fn last_review_date(&self) -> Option<SystemTime>
  {
    self.last_review_date
  }

  pub fn due_date(&self) -> Option<SystemTime>
  {
    self.due_date
  }

  // TODO: Getter for MemoryState

  pub fn learning_step(&self) -> Option<i32>
  {
    self.learning_step
  }
}
