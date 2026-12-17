use axum::{
  extract::Path,
};
use crate::cards::Card;

pub async fn root() -> &'static str
{
  "Zikron"
}

pub async fn get_all_cards()
{

}

pub async fn create_card()
{

}

pub async fn get_card(Path(id): Path<String>) // TODO: Check Deserialize for Uuid
{

}
