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

ApiController::ApiController(cards::CardService& cardService, decks::DeckService& deckService,
                             trantor::EventLoop& worker) noexcept
  : cardService_{cardService}
  , deckService_{deckService}
  , worker_{worker}
{}

void ApiController::createDeck(const drogon::HttpRequestPtr& request, Callback&& callback) {
  const auto json{request->getJsonObject()};

  if (!json || !json->isObject() || !(*json)["name"].isString()) {
    error(callback, drogon::k400BadRequest, "Expected a JSON object with a string name");
    return;
  }

  auto name{(*json)["name"].asString()};
  worker_.queueInLoop([this, name = std::move(name), callback = std::move(callback)] {
    try {
      const auto deck = deckService_.createDeck(name);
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

void ApiController::getDeckById(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t deckId) {
  worker_.queueInLoop([this, deckId, callback = std::move(callback)] {
    try {
      // 1. Fetch deck
      const auto foundDeck = deckService_.getDeckById(deckId);

      // 2. Fetch fields from deck
      Json::Value responseBody;
      responseBody["id"] = foundDeck.getId();
      responseBody["name"] = foundDeck.getName();
      respond(callback, drogon::k200OK, responseBody);
    } catch (const std::out_of_range& exception) {
      error(callback, drogon::k404NotFound, exception.what());
    } catch (const std::exception& exception) {
      LOG_ERROR << exception.what();
      error(callback, drogon::k500InternalServerError, exception.what());
    }
  });
}

void ApiController::createCard(const drogon::HttpRequestPtr& request, Callback&& callback) {
  const auto json = request->getJsonObject();
  if (!json || !json->isObject() || !(*json)["deckId"].isInt64()
      || (*json)["deckId"].asInt64() <= 0
      || !(*json)["cardTypeId"].isInt64() || (*json)["cardTypeId"].asInt64() <= 0) {
    error(callback, drogon::k400BadRequest, "Expected positive integer deckId and cardTypeId");
    return;
  }

  const auto deckId = (*json)["deckId"].asInt64();
  const auto cardTypeId = (*json)["cardTypeId"].asInt64();
  worker_.queueInLoop([this, deckId, cardTypeId, callback = std::move(callback)] {
    try {
      const auto card = cardService_.createCard(deckId, cardTypeId);
      Json::Value body;
      body["id"] = card.getId().toString();
      body["deckId"] = Json::Int64{card.getDeckId()};
      body["cardTypeId"] = Json::Int64{card.getCardTypeId()};
      respond(callback, drogon::k201Created, body);
    } catch (const std::invalid_argument& exception) {
      error(callback, drogon::k400BadRequest, exception.what());
    } catch (const std::out_of_range& exception) {
      error(callback, drogon::k404NotFound, exception.what());
    } catch (const std::exception& exception) {
      LOG_ERROR << exception.what();
      error(callback, drogon::k500InternalServerError, "Could not create card");
    }
  });
}

}
