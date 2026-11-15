#include <zikron/server/ApiController.hpp>
#include <trantor/net/EventLoop.h>

namespace zikron::server {
namespace {

void respond(const ApiController::Callback& callback, drogon::HttpStatusCode status,
             const Json::Value& body) {
  auto response = drogon::HttpResponse::newHttpJsonResponse(body);
  response->setStatusCode(status);
  callback(response);
}

void error(const ApiController::Callback& callback, drogon::HttpStatusCode status,
           const std::string& message) {
  Json::Value body;
  body["error"] = message;
  respond(callback, status, body);
}

}

ApiController::ApiController(const std::filesystem::path& databasePath)
  : decks_{databasePath}, cards_{databasePath} {
  worker_.run();
}

void ApiController::health(const drogon::HttpRequestPtr&, Callback&& callback) {
  Json::Value body;
  body["status"] = "ok";
  respond(callback, drogon::k200OK, body);
}

void ApiController::createDeck(const drogon::HttpRequestPtr& request, Callback&& callback) {
  const auto json = request->getJsonObject();
  if (!json || !json->isObject() || !(*json)["name"].isString()) {
    error(callback, drogon::k400BadRequest, "Expected a JSON object with a string name");
    return;
  }
  auto name = (*json)["name"].asString();
  worker_.getLoop()->queueInLoop([this, name = std::move(name), callback = std::move(callback)] {
    try {
      const auto deck = decks_.createDeck(name);
      Json::Value body;
      body["id"] = Json::Int64{deck.getId()};
      body["name"] = deck.getName();
      respond(callback, drogon::k201Created, body);
    } catch (const std::invalid_argument& exception) {
      error(callback, drogon::k400BadRequest, exception.what());
    } catch (const std::exception& exception) {
      LOG_ERROR << exception.what();
      error(callback, drogon::k500InternalServerError, "Could not create deck");
    }
  });
}

void ApiController::createCard(const drogon::HttpRequestPtr& request, Callback&& callback) {
  const auto json = request->getJsonObject();
  if (!json || !json->isObject() || !(*json)["deckId"].isInt64()
      || (*json)["deckId"].asInt64() <= 0) {
    error(callback, drogon::k400BadRequest, "Expected a JSON object with a positive integer deckId");
    return;
  }
  const auto deckId = (*json)["deckId"].asInt64();
  worker_.getLoop()->queueInLoop([this, deckId, callback = std::move(callback)] {
    try {
      const auto card = cards_.createCard(deckId);
      Json::Value body;
      body["id"] = card.getId().toString();
      body["deckId"] = Json::Int64{card.getDeckId()};
      respond(callback, drogon::k201Created, body);
    } catch (const std::out_of_range& exception) {
      error(callback, drogon::k404NotFound, exception.what());
    } catch (const std::exception& exception) {
      LOG_ERROR << exception.what();
      error(callback, drogon::k500InternalServerError, "Could not create card");
    }
  });
}

}
