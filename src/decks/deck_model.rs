use std::string::String;
use std::time::SystemTime;

const MAX_ICON_CODE_POINTS: usize = 10;

pub struct Deck
{
  id: i64,
  group_id: i64,
  name: String,
  icon: Option<String>,
  date_created: SystemTime,
  date_modified: SystemTime,
}

impl Deck
{
  pub fn new(
      id: i64,
      group_id: i64,
      name: String,
      icon: String,
  ) -> Self
  {
    let creation_time: SystemTime = SystemTime::now();
    Deck
    {
      id: 0,
      group_id,
      name,
      icon,
      date_created: creation_time,
      date_modified: creation_time,
    }
  }

  pub fn id(&self) -> i64
  {
    self.id
  }

  pub fn group_id(&self) -> i64
  {
    self.group_id
  }

  pub fn name(&self) -> &str
  {
    &self.name
  }

  pub fn icon(&self) -> Option<&str>
  {
    &self.icon
  }

  pub fn date_created(&self) -> SystemTime
  {
    self.date_created
  }

  pub fn date_modified(&self) -> SystemTime
  {
    self.date_modified
  }
  pub fn set_group_id(&mut self, group_id: i64)
  {
    self.group_id = group_id;
  }

  pub fn set_name(&mut self, name: String)
  {
    self.name = name;
  }

  pub fn set_icon(&mut self, icon: String)
  {
    self.icon = icon;
  }
}
