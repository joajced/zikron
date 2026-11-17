#pragma once

#include <drogon/HttpController.h>
#include <zikron/cards/CardService.hpp>
#include <zikron/decks/DeckService.hpp>
namespace trantor {
class EventLoop;
}

namespace zikron::server {

class ApiController : public drogon::HttpController<ApiController, false> {
public:
  ApiController(cards::CardService& cardService, decks::DeckService& deckService,
                trantor::EventLoop& worker) noexcept;

  METHOD_LIST_BEGIN
  ADD_METHOD_TO(ApiController::createDeck, "/api/decks", drogon::Post);
  ADD_METHOD_TO(ApiController::getDeckById, "/api/decks/{id}", drogon::Get);
  ADD_METHOD_TO(ApiController::createCard, "/api/cards", drogon::Post);
  METHOD_LIST_END

  using Callback = std::function<void(const drogon::HttpResponsePtr&)>;
  void createDeck(const drogon::HttpRequestPtr& request, Callback&& callback);
  void getDeckById(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t deckId);
  void createCard(const drogon::HttpRequestPtr& request, Callback&& callback);

private:
  cards::CardService& cardService_;
  decks::DeckService& deckService_;
  trantor::EventLoop& worker_;
};

}
