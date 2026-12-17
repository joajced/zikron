#pragma once

#include <drogon/HttpController.h>
#include <zikron/cards/CardService.hpp>
#include <zikron/cards/TemplateService.hpp>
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
      cards::TemplateService& templateService,
      decks::DeckService& deckService,
      review::ReviewService& reviewService,
      trantor::EventLoop& worker
  ) noexcept;

  METHOD_LIST_BEGIN

  /* Cards */

  ADD_METHOD_TO(ApiController::getAllCards,      "/api/cards", drogon::Get);
  ADD_METHOD_TO(ApiController::createCard,       "/api/cards", drogon::Post);

  ADD_METHOD_TO(ApiController::getCard,          "/api/cards/{id}", drogon::Get);
  ADD_METHOD_TO(ApiController::editCard,         "/api/cards/{id}", drogon::Put);
  ADD_METHOD_TO(ApiController::moveCard,         "/api/cards/{id}/deck", drogon::Patch);
  ADD_METHOD_TO(ApiController::deleteCard,       "/api/cards/{id}", drogon::Delete);
  ADD_METHOD_TO(ApiController::getCardIntervals, "/api/cards/{id}/intervals", drogon::Get);

  ADD_METHOD_TO(ApiController::prepareCardDeletion, "/api/cards/bulk-delete/preview", drogon::Post);
  ADD_METHOD_TO(ApiController::confirmCardDeletion, "/api/cards/bulk-delete", drogon::Post);
  ADD_METHOD_TO(ApiController::addTagsToCards,      "/api/cards/bulk-tags", drogon::Post);

  ADD_METHOD_TO(ApiController::previewCardImport, "/api/cards/import/preview", drogon::Post);
  ADD_METHOD_TO(ApiController::confirmCardImport, "/api/cards/import", drogon::Post);

  /* Templates */

  ADD_METHOD_TO(ApiController::getAllTemplates,       "/api/templates", drogon::Get);
  ADD_METHOD_TO(ApiController::createTemplate,        "/api/templates", drogon::Post);

  ADD_METHOD_TO(ApiController::getTemplate,           "/api/templates/{id}", drogon::Get);
  ADD_METHOD_TO(ApiController::editTemplate,          "/api/templates/{id}", drogon::Put);
  ADD_METHOD_TO(ApiController::renameTemplate,        "/api/templates/{id}", drogon::Patch);
  ADD_METHOD_TO(ApiController::deleteTemplate,        "/api/templates/{id}", drogon::Delete);

  ADD_METHOD_TO(ApiController::duplicateTemplate,     "/api/templates/{id}/duplicate", drogon::Post);
  ADD_METHOD_TO(ApiController::previewFieldRemoval,    "/api/templates/{id}/field-removal-preview", drogon::Post);

  ADD_METHOD_TO(ApiController::reorderFieldsForTemplate,  "/api/templates/{id}/field-order", drogon::Put);
  ADD_METHOD_TO(ApiController::setFrontFieldsForTemplate, "/api/templates/{id}/front-fields", drogon::Put);
  ADD_METHOD_TO(ApiController::setSortFieldForTemplate,   "/api/templates/{id}/sort-field", drogon::Put);

  ADD_METHOD_TO(ApiController::getAllCardsOfTemplate,     "/api/templates/{id}/cards", drogon::Get);

  ADD_METHOD_TO(ApiController::getAllFieldsForTemplate,   "/api/templates/{id}/fields", drogon::Get);
  ADD_METHOD_TO(ApiController::createFieldForTemplate,    "/api/templates/{id}/fields", drogon::Post);

  ADD_METHOD_TO(ApiController::renameFieldForTemplate,    "/api/templates/{id}/fields/{fieldId}", drogon::Patch);
  ADD_METHOD_TO(ApiController::deleteFieldForTemplate,    "/api/templates/{id}/fields/{fieldId}", drogon::Delete);

  /* Decks */

  ADD_METHOD_TO(ApiController::getAllDecks,         "/api/decks", drogon::Get);
  ADD_METHOD_TO(ApiController::createDeck,          "/api/decks", drogon::Post);

  ADD_METHOD_TO(ApiController::getDeckReviewCounts, "/api/decks/review-counts", drogon::Get);
  ADD_METHOD_TO(ApiController::getReviewCountsForDeck, "/api/decks/{id}/review-counts", drogon::Get);

  ADD_METHOD_TO(ApiController::getDeck,             "/api/decks/{id}", drogon::Get);
  ADD_METHOD_TO(ApiController::editDeck,            "/api/decks/{id}", drogon::Patch);
  ADD_METHOD_TO(ApiController::deleteDeck,          "/api/decks/{id}", drogon::Delete);

  ADD_METHOD_TO(ApiController::getDeckOptions,      "/api/decks/{id}/options", drogon::Get);
  ADD_METHOD_TO(ApiController::editDeckOptions,     "/api/decks/{id}/options", drogon::Patch);

  ADD_METHOD_TO(ApiController::getAllCardsInDeck,   "/api/decks/{id}/cards", drogon::Get);
  ADD_METHOD_TO(ApiController::getNextCardInDeck,   "/api/decks/{id}/next-card", drogon::Get);

  ADD_METHOD_TO(ApiController::getReviewBatch, "/api/decks/{id}/review-batch", drogon::Get);

  /* Reviews */

  // TODO: Get review history should also be included here sometime
  ADD_METHOD_TO(ApiController::submitReview, "/api/reviews", drogon::Post);

  /* Tags */

  ADD_METHOD_TO(ApiController::getAllTags, "/api/tags", drogon::Get);

  METHOD_LIST_END

  using Callback = std::function<void(const drogon::HttpResponsePtr&)>;

  void getAllCards(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void createCard(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getCard(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const;
  void editCard(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const;
  void moveCard(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const;
  void deleteCard(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const;
  void getCardIntervals(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const;
  void prepareCardDeletion(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void confirmCardDeletion(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void addTagsToCards(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void previewCardImport(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void confirmCardImport(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getAllTemplates(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void createTemplate(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void editTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void renameTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void deleteTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void duplicateTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void previewFieldRemoval(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void reorderFieldsForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void setFrontFieldsForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void setSortFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void getAllCardsOfTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void getAllFieldsForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void createFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void renameFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id, std::string fieldId) const;
  void deleteFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id, std::string fieldId) const;
  void getAllDecks(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getDeckReviewCounts(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getReviewCountsForDeck(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const;
  void createDeck(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void editDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void deleteDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void getDeckOptions(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const;
  void editDeckOptions(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void getAllCardsInDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void getNextCardInDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const;
  void getReviewBatch(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const;
  void submitReview(const drogon::HttpRequestPtr& request, Callback&& callback) const;
  void getAllTags(const drogon::HttpRequestPtr& request, Callback&& callback) const;

private:
  Json::Value reviewBatch(std::int64_t deckId, TimestampSecs now, std::optional<Uuid> displayedCard,
                          const Json::Value& cachedCards, std::optional<Uuid> reviewedCard = std::nullopt) const;
  void enqueue(Callback callback, drogon::HttpStatusCode status, std::function<Json::Value()> operation) const;

  struct PendingCardDeletion {
    std::string token;
    std::vector<Uuid> ids;
    std::chrono::steady_clock::time_point expiresAt;
  };

  // Accessed only by operations on the API worker.
  mutable std::deque<PendingCardDeletion> pendingCardDeletions_;

  struct PendingCardImport {
    std::string token;
    cards::CardImport batch;
    std::vector<std::size_t> duplicates;
    std::chrono::steady_clock::time_point expiresAt;
    std::optional<Json::Value> result;
  };

  mutable std::deque<PendingCardImport> pendingCardImports_;

  cards::CardService& cardService_;
  decks::DeckService& deckService_;
  cards::TemplateService& templateService_;
  review::ReviewService& reviewService_;
  trantor::EventLoop& worker_;
};

}
