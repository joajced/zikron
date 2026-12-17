use serde::{Deserialize, Serialize};

#[derive(Deserialize)]
pub struct CreateCard
{
  id: i32 // TODO: Check Deserialize for Uuid
}
