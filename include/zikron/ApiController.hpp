#pragma once

#include <drogon/HttpController.h>
#include <zikron/cards/CardService.hpp>
#include <zikron/cards/CardTypeService.hpp>
#include <zikron/decks/DeckService.hpp>
#include <zikron/review/ReviewService.hpp>

namespace trantor {
class EventLoop;
}

namespace zikron {

class ApiController : public drogon::HttpController<ApiController, false> {
public:
  ApiController(
      cards::CardService& cardService,
      cards::CardTypeService& cardTypeService,
      decks::DeckService& deckService,
      review::ReviewService& reviewService,
      trantor::EventLoop& worker
  ) noexcept;

  METHOD_LIST_BEGIN
  ADD_METHOD_TO(ApiController::browseCards,       "/api/cards", drogon::Get);
  ADD_METHOD_TO(ApiController::createCard,        "/api/cards", drogon::Post);
  ADD_METHOD_TO(ApiController::getCardById,       "/api/cards/{cardId}", drogon::Get);
  ADD_METHOD_TO(ApiController::deleteCard,        "/api/cards/{cardId}", drogon::Delete);
  ADD_METHOD_TO(ApiController::updateCardContent, "/api/cards/{cardId}/content", drogon::Put);

  ADD_METHOD_TO(ApiController::getCardTypes,         "/api/card-types", drogon::Get);
  ADD_METHOD_TO(ApiController::createCardType,       "/api/card-types", drogon::Post);
  ADD_METHOD_TO(ApiController::getCardTypeById,      "/api/card-types/{cardTypeId}", drogon::Get);
  ADD_METHOD_TO(ApiController::getCardsByCardTypeId, "/api/card-types/{cardTypeId}/cards", drogon::Get);
  ADD_METHOD_TO(ApiController::renameField,          "/api/card-types/{cardTypeId}/fields/{fieldId}", drogon::Patch);
  ADD_METHOD_TO(ApiController::reorderFields,        "/api/card-types/{cardTypeId}/field-order", drogon::Put);
  ADD_METHOD_TO(ApiController::setSortField,         "/api/card-types/{cardTypeId}/sort-field", drogon::Put);

  ADD_METHOD_TO(ApiController::getAllDecks,      "/api/decks", drogon::Get);
  ADD_METHOD_TO(ApiController::createDeck,       "/api/decks", drogon::Post);
  ADD_METHOD_TO(ApiController::getDeckById,      "/api/decks/{id}", drogon::Get);
  ADD_METHOD_TO(ApiController::getCardsByDeckId, "/api/decks/{deckId}/cards", drogon::Get);
  ADD_METHOD_TO(ApiController::renameDeck,       "/api/decks/{deckId}", drogon::Patch);

  ADD_METHOD_TO(ApiController::submitReview, "/api/reviews", drogon::Post);

  ADD_METHOD_TO(ApiController::getTags, "/api/tags", drogon::Get);
  METHOD_LIST_END

  using Callback = std::function<void(const drogon::HttpResponsePtr&)>;

  void browseCards(const drogon::HttpRequestPtr&, Callback&&) const;
  void createCard(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getCardById(const drogon::HttpRequestPtr& request, Callback&& callback, std::string cardId) const;
  void deleteCard(const drogon::HttpRequestPtr&, Callback&&, std::string cardId) const;
  void updateCardContent(const drogon::HttpRequestPtr& request, Callback&& callback, std::string cardId) const;

  void getCardTypes(const drogon::HttpRequestPtr&, Callback&&) const;
  void createCardType(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getCardTypeById(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t cardTypeId) const;
  void getCardsByCardTypeId(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t cardTypeId) const;
  void renameField(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t cardTypeId, std::string fieldId) const;
  void reorderFields(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t cardTypeId) const;
  void setSortField(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t cardTypeId) const;

  void getAllDecks(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void createDeck(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getDeckById(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t deckId) const;
  void getCardsByDeckId(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t deckId) const;
  void renameDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t deckId) const;

  void submitReview(const drogon::HttpRequestPtr& request, Callback&& callback) const;

  void getTags(const drogon::HttpRequestPtr&, Callback&&) const;

private:
  void enqueue(Callback callback, drogon::HttpStatusCode status, std::function<Json::Value()> operation) const;

  cards::CardService& cardService_;
  decks::DeckService& deckService_;
  cards::CardTypeService& cardTypeService_;
  review::ReviewService& reviewService_;
  trantor::EventLoop& worker_;
};

}
