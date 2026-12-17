mod api;
mod cards;
mod persistence;
mod review;

use std::net::TcpListener;
use axum::{
  routing::get,
  Router
};

#[tokio::main]
async fn main()
{
  let app = Router::new()
      .route("/", get(crate::api::root))
      .route("/api/cards/", get(crate::api::root));

  let listener = tokio::net::TcpListener::bind("0.0.0.0:3000")
      .await.unwrap();

  axum::serve(listener, app).await.unwrap();
}
