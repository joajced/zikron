mod api;
mod cards;
mod persistence;
mod review;

use std::net::TcpListener;
use axum::{
  extract::Path,
  routing::get,
  Router
};

#[tokio::main]
async fn main()
{
  let app = Router::new()
      .route("/", get(crate::api::root))
      .route("/api/cards",
          get(crate::api::get_all_cards)
          .post(crate::api::create_card))
      .route("/api/cards/{id}",
          get(crate::api::get_card));

  let listener = tokio::net::TcpListener::bind("0.0.0.0:8080")
      .await
      .unwrap();

  axum::serve(listener, app).await;
}
