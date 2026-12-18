use crate::review::ReviewPhase;
use std::collections::BTreeSet;
use std::collections::HashMap;
use std::string::String;
use std::time::SystemTime;
use uuid::Uuid;

pub struct Card
{
  pub(super) id: Uuid,
  pub(super) deck_id: i64,
  pub(super) template_id: i64,
  pub(super) date_created: SystemTime,
  pub(super) date_modified: SystemTime,
  pub(super) fields: HashMap<Uuid, String>, // global field UUID -> field content (HTML)
  pub(super) sort_field: String,
  pub(super) tags: BTreeSet<String>,
  pub(super) review_phase: ReviewPhase,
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
}
