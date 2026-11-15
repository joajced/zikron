#pragma once

#include <drogon/HttpController.h>
#include <trantor/net/EventLoopThread.h>
#include <zikron/decks/DeckService.hpp>
#include <zikron/cards/CardService.hpp>

namespace zikron::server {

class ApiController : public drogon::HttpController<ApiController, false> {
public:
  explicit ApiController(const std::filesystem::path& databasePath);

  METHOD_LIST_BEGIN
  ADD_METHOD_TO(ApiController::health, "/api/health", drogon::Get);
  ADD_METHOD_TO(ApiController::createDeck, "/api/decks", drogon::Post);
  ADD_METHOD_TO(ApiController::createCard, "/api/cards", drogon::Post);
  METHOD_LIST_END

  using Callback = std::function<void(const drogon::HttpResponsePtr&)>;
  void health(const drogon::HttpRequestPtr& request, Callback&& callback);
  void createDeck(const drogon::HttpRequestPtr& request, Callback&& callback);
  void createCard(const drogon::HttpRequestPtr& request, Callback&& callback);

private:
  // Initialize decks before cards. All service calls run on the one worker.
  decks::DeckService decks_;
  cards::CardService cards_;
  // Destroy the worker before its services so pending work cannot outlive them.
  trantor::EventLoopThread worker_;
};

}
