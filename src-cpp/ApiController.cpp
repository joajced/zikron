#include <trantor/net/EventLoop.h>
#include <zikron/ApiController.hpp>
#include <zikron/review/ReviewSettings.hpp>

namespace zikron {

namespace {

void respond(const ApiController::Callback& callback, drogon::HttpStatusCode status,
             const Json::Value& body) {
  auto response = drogon::HttpResponse::newHttpJsonResponse(body);
  response->setStatusCode(status);
  response->addHeader("Cache-Control", "no-store");
  callback(response);
}

void error(const ApiController::Callback& callback, const drogon::HttpStatusCode status,
           const std::string& message) {
  Json::Value body;
  body["error"] = message;
  respond(callback, status, body);
}

Json::Value toJson(const std::vector<cards::FieldDefinition>& definitions) {
  Json::Value result{Json::arrayValue};
  for (const auto& [id, name] : definitions) {
    Json::Value field;
    field["id"] = id.toString();
    field["name"] = name;
    result.append(std::move(field));
  }
  return result;
}

Json::Value toJson(const decks::Deck& deck) {
  Json::Value result;
  result["id"] = Json::Int64{deck.getId()};
  result["name"] = deck.getName();
  result["icon"] = deck.getIcon();
  result["deckOptionsGroupId"] = Json::Int64{deck.getDeckOptionsGroupId()};
  return result;
}

Json::Value toJson(const decks::DeckOptionsGroup& options) {
  Json::Value result;
  result["id"] = Json::Int64{options.id};
  result["name"] = options.name;
  result["config"]["newCardsPerDay"] = options.newCardsPerDay;
  result["config"]["maximumReviewsPerDay"] = options.maximumReviewsPerDay;
  auto& steps = result["scheduling"]["learningSteps"];
  steps = Json::Value{Json::arrayValue};
  for (const auto delay : review::DEFAULT_LEARNING_STEPS) steps.append(Json::Int64{delay.count()});
  result["scheduling"]["learnAheadLimit"] = Json::Int64{std::chrono::duration_cast<std::chrono::seconds>(review::DEFAULT_LEARN_AHEAD_LIMIT).count()};
  result["scheduling"]["desiredRetention"] = review::DEFAULT_DESIRED_RETENTION;
  auto& parameters = result["scheduling"]["fsrsParameters"];
  parameters = Json::Value{Json::arrayValue};
  for (const auto value : review::DEFAULT_PARAMETERS) parameters.append(value);
  return result;
}

Json::Value toJson(const cards::Template& type) {
  Json::Value result;
  result["id"] = Json::Int64{type.getId()};
  result["name"] = type.getName();
  result["builtIn"] = type.isBuiltIn();
  result["revision"] = type.getRevision();
  result["fieldDefinitions"] = toJson(type.getFieldDefinitions());
  result["frontFieldIds"] = Json::Value{Json::arrayValue};
  for (const auto& id : type.getFrontFieldIds()) result["frontFieldIds"].append(id.toString());
  result["sortFieldId"] = type.getSortFieldId() ? Json::Value{type.getSortFieldId()->toString()} : Json::Value{};
  return result;
}

Json::Value toJson(const cards::Card& card) {
  Json::Value result;
  result["id"] = card.getId().toString();
  result["deckId"] = Json::Int64{card.getDeckId()};
  result["templateId"] = Json::Int64{card.getTemplateId()};
  result["dateCreated"] = Json::Int64{card.getDateCreated().time_since_epoch().count()};
  result["dateModified"] = Json::Int64{card.getDateModified().time_since_epoch().count()};
  result["reviewPhase"] = static_cast<Json::Int>(card.getReviewPhase());
  result["learningStep"] = card.getLearningStep() ? Json::Value{*card.getLearningStep()} : Json::Value{};
  result["sortField"] = card.getSortField();
  result["dueDate"] = card.getDueDate() ? Json::Value{Json::Int64{card.getDueDate()->time_since_epoch().count()}} : Json::Value{};
  result["lastReviewDate"] = card.getLastReviewDate() ? Json::Value{Json::Int64{card.getLastReviewDate()->time_since_epoch().count()}} : Json::Value{};
  result["memoryState"] = Json::Value{};
  if (const auto state = card.getMemoryState()) {
    result["memoryState"]["s_long"] = state->s_long;
    result["memoryState"]["s_short"] = state->s_short;
    result["memoryState"]["d"] = state->d;
  }
  result["fields"] = Json::Value{Json::objectValue};
  for (const auto& [id, value] : card.getFields()) result["fields"][id.toString()] = value;
  result["tags"] = Json::Value{Json::arrayValue};
  for (const auto& tag : card.getTags()) result["tags"].append(tag);

  return result;
}

Json::Value toJson(const std::vector<cards::Card>& cards) {
  Json::Value result{Json::arrayValue};
  for (const auto& card : cards) result.append(toJson(card));
  return result;
}

Json::Value toJson(const review::ReviewCounts& counts) {
  Json::Value result;
  result["newCards"] = Json::Int64{counts.newCards};
  result["learning"] = Json::Int64{counts.learning};
  result["due"] = Json::Int64{counts.due};
  result["newCompleted"] = Json::Int64{counts.newCompleted};
  result["newTotal"] = Json::Int64{counts.newTotal};
  result["dueCompleted"] = Json::Int64{counts.dueCompleted};
  result["dueTotal"] = Json::Int64{counts.dueTotal};
  return result;
}

Json::Value toJson(const review::ScheduledReview& review) {
  Json::Value result;
  result["grade"] = static_cast<Json::UInt>(review.grade);
  result["reviewDate"] = Json::Int64{review.reviewDate.time_since_epoch().count()};
  result["interval"] = Json::Int64{review.interval.count()};
  result["dueDate"] = Json::Int64{review.dueDate.time_since_epoch().count()};
  result["memoryState"]["s_long"] = review.memoryState.s_long;
  result["memoryState"]["s_short"] = review.memoryState.s_short;
  result["memoryState"]["d"] = review.memoryState.d;
  return result;
}

Json::Value requestBody(const drogon::HttpRequestPtr& request) {
  const auto json = request->getJsonObject();
  return json ? *json : Json::Value{};
}

void requireObject(const Json::Value& body) {
  if (!body.isObject()) throw std::invalid_argument{"Expected a JSON object"};
}

void applyBrowseParameter(cards::BrowseQuery& query, const std::string& key, const std::string& value) {
  const auto integer = [](const std::string& text) {
    std::int64_t value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) throw std::invalid_argument{"Invalid integer parameter"};
    return value;
  };

  if (key == "deckId") query.deckId = integer(value);
  else if (key == "templateId") query.templateId = integer(value);
  else if (key == "reviewPhase") {
    const auto phase = integer(value);
    if (phase < 0 || phase > 2) throw std::invalid_argument{"Invalid review phase"};
    query.reviewPhase = static_cast<review::ReviewPhase>(phase);
  } else if (key == "tag") query.tag = value;
  else if (key == "untagged") {
    if (value != "true") throw std::invalid_argument{"Expected untagged=true"};
    query.untagged = true;
  } else if (key == "search") query.search = value;
  else if (key == "page") query.page = integer(value);
  else if (key == "sort") query.sort = value;
  else if (key == "direction") {
    if (value != "asc" && value != "desc") throw std::invalid_argument{"Invalid sort direction"};
    query.descending = value == "desc";
  } else throw std::invalid_argument{"Unknown Browse parameter"};
}

std::set<Uuid> readCardIds(const Json::Value& values) {
  if (!values.isArray()) throw std::invalid_argument{"Expected an array of card IDs"};
  std::set<Uuid> ids;
  for (const auto& value : values) {
    if (!value.isString()) throw std::invalid_argument{"Expected a card UUID"};
    ids.insert(Uuid::fromString(value.asString()));
  }
  return ids;
}

std::vector<Uuid> resolveCardSelection(cards::CardService& service, const Json::Value& selection) {
  requireObject(selection);
  if (selection.isMember("ids") && selection.size() == 1) {
    const auto ids = readCardIds(selection["ids"]);
    return {ids.begin(), ids.end()};
  }
  if (!selection["filter"].isObject() || !selection.isMember("except") || selection.size() != 2) {
    throw std::invalid_argument{"Expected card IDs or a Browse filter with exclusions"};
  }
  cards::BrowseQuery query;
  for (const auto& key : selection["filter"].getMemberNames()) {
    if (key != "deckId" && key != "templateId" && key != "reviewPhase" && key != "tag" && key != "untagged" && key != "search") {
      throw std::invalid_argument{"Unknown selection filter"};
    }
    const auto& value = selection["filter"][key];
    if (!value.isString()) throw std::invalid_argument{"Expected a string filter value"};
    applyBrowseParameter(query, key, value.asString());
  }
  return service.getMatchingCardIds(query, readCardIds(selection["except"]));
}

void requireEditableContent(const Json::Value& body) {
  for (const auto key : {"sortField", "dueDate", "lastReviewDate", "memoryState", "reviewPhase", "learningStep"}) {
    if (body.isMember(key)) throw std::invalid_argument{std::string{key} + " is read-only"};
  }
}

std::int64_t readId(const Json::Value& body, const char* key) {
  if (!body[key].isInt64() || body[key].asInt64() <= 0) {
    throw std::invalid_argument{std::string{"Expected a positive integer "} + key};
  }
  return body[key].asInt64();
}

std::string readName(const Json::Value& body) {
  if (!body["name"].isString()) throw std::invalid_argument{"Expected a string name"};
  return body["name"].asString();
}

std::optional<std::string> readOptionalString(const Json::Value& body, const char* key) {
  if (!body.isMember(key)) return std::nullopt;
  if (!body[key].isString()) throw std::invalid_argument{std::string{"Expected a string "} + key};
  return body[key].asString();
}

std::map<Uuid, std::string> readFields(const Json::Value& fields) {
  if (!fields.isObject()) throw std::invalid_argument{"Expected fields to be a UUID-to-HTML object"};
  std::map<Uuid, std::string> result;
  for (auto field = fields.begin(); field != fields.end(); ++field) {
    if (!field->isString()) throw std::invalid_argument{"Field values must be strings"};
    if (!result.emplace(Uuid::fromString(field.name()), field->asString()).second) {
      throw std::invalid_argument{"Duplicate field UUID"};
    }
  }
  return result;
}

std::set<std::string> readTags(const Json::Value& tags) {
  if (!tags.isArray()) throw std::invalid_argument{"Expected tags to be an array of strings"};
  std::set<std::string> result;
  for (const auto& tag : tags) {
    if (!tag.isString()) throw std::invalid_argument{"Tags must be strings"};
    result.insert(tag.asString());
  }
  return result;
}

}

ApiController::ApiController(
    cards::CardService& cardService,
    cards::TemplateService& templateService,
    decks::DeckService& deckService,
    review::ReviewService& reviewService,
    trantor::EventLoop& worker) noexcept
  : cardService_{cardService}
  , deckService_{deckService}
  , templateService_{templateService}
  , reviewService_{reviewService}
  , worker_{worker}
{}

void ApiController::getAllCards(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  const auto params{request->getParameters()};

  enqueue(std::move(callback), drogon::k200OK, [this, params] {
    cards::BrowseQuery query;
    for (const auto& [key, value] : params) applyBrowseParameter(query, key, value);

    const auto page = cardService_.browseCards(query);
    Json::Value result;
    result["total"] = Json::Int64{page.total};
    result["items"] = Json::Value{Json::arrayValue};
    for (const auto& card : page.items) {
      Json::Value row;
      row["id"] = card.id.toString();
      row["sortField"] = card.sortField;
      row["answer"] = card.answer;
      row["question"] = card.question;
      row["dueDate"] = card.dueDate ? Json::Value{Json::Int64{card.dueDate->time_since_epoch().count()}} : Json::Value{};
      row["dateModified"] = Json::Int64{card.dateModified.time_since_epoch().count()};
      row["dateCreated"] = Json::Int64{card.dateCreated.time_since_epoch().count()};
      row["deckName"] = card.deckName;
      row["templateName"] = card.templateName;
      row["tags"] = Json::Value{Json::arrayValue};
      for (const auto& tag : card.tags) row["tags"].append(tag);
      row["reviewPhase"] = static_cast<Json::Int>(card.reviewPhase);
      row["learningStep"] = card.learningStep ? Json::Value{*card.learningStep} : Json::Value{};
      row["lastReviewDate"] = card.lastReviewDate
        ? Json::Value{Json::Int64{card.lastReviewDate->time_since_epoch().count()}} : Json::Value{};
      row["longStability"] = card.memoryState ? Json::Value{card.memoryState->s_long} : Json::Value{};
      row["shortStability"] = card.memoryState ? Json::Value{card.memoryState->s_short} : Json::Value{};
      row["difficulty"] = card.memoryState ? Json::Value{card.memoryState->d} : Json::Value{};
      result["items"].append(std::move(row));
    }
    return result;
  });
}

void ApiController::createCard(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k201Created, [this, body = requestBody(request)] {
    requireObject(body);
    requireEditableContent(body);
    auto fields = body.isMember("fields") ? readFields(body["fields"]) : std::map<Uuid, std::string>{};
    auto tags = body.isMember("tags") ? readTags(body["tags"]) : std::set<std::string>{};
    return toJson(
      cardService_.createCard(readId(body, "deckId"),
      readId(body, "templateId"),
      std::move(fields), std::move(tags))
    );
  });
}

void ApiController::getCard(const drogon::HttpRequestPtr&, Callback&& callback, std::string id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id = std::move(id)] {
    return toJson(cardService_.getCardById(Uuid::fromString(id)));
  });
}

void ApiController::editCard(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id = std::move(id), body = requestBody(request)] {
    requireObject(body);
    requireEditableContent(body);
    return toJson(
      cardService_.updateCardContent(Uuid::fromString(id),
      readFields(body["fields"]), readTags(body["tags"]))
    );
  });
}

void ApiController::moveCard(const drogon::HttpRequestPtr& request, Callback&& callback, std::string id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id = std::move(id), body = requestBody(request)] {
    requireObject(body);
    return toJson(cardService_.moveCard(Uuid::fromString(id), readId(body, "deckId")));
  });
}

void ApiController::deleteCard(const drogon::HttpRequestPtr&, Callback&& callback, std::string id) const {
  enqueue(std::move(callback), drogon::k204NoContent, [this, id = std::move(id)] {
    cardService_.deleteCard(Uuid::fromString(id));
    return Json::Value{};
  });
}

void ApiController::prepareCardDeletion(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, body = requestBody(request)] {
    auto ids = resolveCardSelection(cardService_, body);
    if (ids.empty()) throw std::invalid_argument{"Select at least one card."};
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(pendingCardDeletions_, [now](const auto& entry) { return entry.expiresAt <= now; });
    constexpr std::size_t maximumPendingDeletions{16};
    if (pendingCardDeletions_.size() == maximumPendingDeletions) pendingCardDeletions_.pop_front();
    Json::Value result;
    result["count"] = Json::Int64{std::ssize(ids)};
    const auto token = Uuid::generateV4().toString();
    result["token"] = token;
    pendingCardDeletions_.push_back({token, std::move(ids), now + std::chrono::minutes{5}});
    return result;
  });
}

void ApiController::confirmCardDeletion(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, body = requestBody(request)] {
    requireObject(body);
    const auto token = readOptionalString(body, "token");
    if (!token || token->empty()) throw std::invalid_argument{"Expected a delete confirmation token"};
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(pendingCardDeletions_, [now](const auto& entry) { return entry.expiresAt <= now; });
    const auto pending = std::ranges::find(pendingCardDeletions_, *token, &PendingCardDeletion::token);
    if (pending == pendingCardDeletions_.end()) {
      throw std::out_of_range{"This confirmation expired. Close the dialog and choose Delete again."};
    }
    Json::Value result;
    result["count"] = Json::Int64{cardService_.deleteCards(pending->ids)};
    result["ids"] = Json::Value{Json::arrayValue};
    for (const auto& id : pending->ids) result["ids"].append(id.toString());
    pendingCardDeletions_.erase(pending);
    return result;
  });
}

void ApiController::addTagsToCards(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, body = requestBody(request)] {
    requireObject(body);
    const auto ids = resolveCardSelection(cardService_, body["selection"]);
    Json::Value result;
    result["count"] = Json::Int64{cardService_.addTagsToCards(ids, readTags(body["tags"]))};
    return result;
  });
}

void ApiController::previewCardImport(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, body = requestBody(request)] {
    requireObject(body);
    if (!body["rows"].isArray() || !body["templateRevision"].isString()) {
      throw std::invalid_argument{"Expected import rows and a template revision."};
    }
    cards::CardImport batch{
      readId(body, "deckId"), readId(body, "templateId"), body["templateRevision"].asString(), {}
    };
    deckService_.getDeckById(batch.deckId);
    batch.rows.reserve(body["rows"].size());
    for (const auto& row : body["rows"]) {
      requireObject(row);
      batch.rows.push_back({readFields(row["fields"]), readTags(row["tags"])});
    }
    auto duplicates = cardService_.previewImport(batch);
    Json::Value result;
    result["duplicates"] = Json::Value{Json::arrayValue};
    for (const auto row : duplicates) result["duplicates"].append(Json::UInt64{row});
    const auto token = Uuid::generateV4().toString();
    result["token"] = token;

    const auto now = std::chrono::steady_clock::now();
    std::erase_if(pendingCardImports_, [now](const auto& entry) { return entry.expiresAt <= now; });
    constexpr std::size_t maximumPendingImports{16};
    if (pendingCardImports_.size() == maximumPendingImports) pendingCardImports_.pop_front();
    pendingCardImports_.push_back({token, std::move(batch), std::move(duplicates), now + std::chrono::minutes{10}, {}});
    return result;
  });
}

void ApiController::confirmCardImport(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, body = requestBody(request)] {
    requireObject(body);
    if (!body["token"].isString() || !body["allowDuplicates"].isArray()) {
      throw std::invalid_argument{"Expected an import token and duplicate selections."};
    }
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(pendingCardImports_, [now](const auto& entry) { return entry.expiresAt <= now; });
    const auto pending = std::ranges::find(pendingCardImports_, body["token"].asString(), &PendingCardImport::token);
    if (pending == pendingCardImports_.end()) {
      throw std::out_of_range{"This import preview expired. Preview the import again."};
    }
    if (pending->result) return *pending->result;

    std::set<std::size_t> allowed;
    for (const auto& row : body["allowDuplicates"]) {
      if (!row.isUInt64() || row.asUInt64() >= pending->batch.rows.size()) {
        throw std::invalid_argument{"Invalid duplicate row index."};
      }
      allowed.insert(static_cast<std::size_t>(row.asUInt64()));
    }
    Json::Value result;
    result["created"] = Json::UInt64{0};
    result["skipped"] = Json::UInt64{0};
    deckService_.getDeckById(pending->batch.deckId);
    const auto created = cardService_.importCards(pending->batch, pending->duplicates, allowed);
    result["created"] = Json::UInt64{created};
    result["skipped"] = Json::UInt64{pending->batch.rows.size() - created};
    pending->result.emplace(result);
    pending->batch.rows.clear();
    pending->duplicates.clear();
    return result;
  });
}

void ApiController::getCardIntervals(const drogon::HttpRequestPtr&, Callback&& callback, std::string id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id = std::move(id)] {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    Json::Value result{Json::arrayValue};
    for (const auto& outcome : reviewService_.calculateIntervals(Uuid::fromString(id), now)) {
      result.append(toJson(outcome));
    }
    return result;
  });
}

namespace {

std::size_t readFieldPosition(const Json::Value& value) {
  if (!value.isUInt()) throw std::invalid_argument{"Expected a nonnegative field position"};
  return value.asUInt();
}

std::string readTypeRevision(const Json::Value& body) {
  if (!body["revision"].isString()) throw std::invalid_argument{"Expected a template revision"};
  return body["revision"].asString();
}

cards::TemplateDraft readTemplateDraft(const Json::Value& body) {
  cards::TemplateDraft draft{readName(body), {}, readFieldPosition(body["sortFieldPosition"]), {}};
  if (!body["fields"].isArray() || !body["frontFieldPositions"].isArray()) {
    throw std::invalid_argument{"Expected field definitions and front field positions"};
  }
  for (const auto& field : body["fields"]) {
    requireObject(field);
    if (!field["id"].isNull() && !field["id"].isString()) throw std::invalid_argument{"Expected a field UUID"};
    draft.fields.push_back({field["id"].isNull() ? std::optional<Uuid>{} : Uuid::fromString(field["id"].asString()),
                            readName(field)});
  }
  for (const auto& position : body["frontFieldPositions"]) draft.frontFieldPositions.push_back(readFieldPosition(position));
  return draft;
}

}

void ApiController::getAllTemplates(const drogon::HttpRequestPtr&, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this] {
    Json::Value result{Json::arrayValue};
    const auto counts = templateService_.countCardsByTemplate();
    for (const auto& type : templateService_.getAllTemplates()) {
      auto entry = toJson(type);
      const auto count = counts.find(type.getId());
      entry["cardCount"] = Json::Int64{count == counts.end() ? 0 : count->second};
      result.append(std::move(entry));
    }
    return result;
  });
}

void ApiController::createTemplate(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k201Created, [this, body = requestBody(request)] {
    requireObject(body);
    if (body.isMember("sortFieldPosition")) return toJson(templateService_.createTemplate(readTemplateDraft(body)));
    if (!body["fields"].isArray()) throw std::invalid_argument{"Expected fields to be an array of names"};
    std::vector<std::string> names;
    for (const auto& name : body["fields"]) {
      if (!name.isString()) throw std::invalid_argument{"Field names must be strings"};
      names.push_back(name.asString());
    }
    return toJson(templateService_.createTemplate(readName(body), std::move(names)));
  });
}

void ApiController::getTemplate(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    return toJson(templateService_.getTemplateById(id));
  });
}

void ApiController::editTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    const auto& expected = body["expectedFieldLoss"];
    if (!expected.isObject()) throw std::invalid_argument{"Expected a field removal count object"};
    persistence::TemplateRepository::FieldCounts counts;
    for (const auto& field : expected.getMemberNames()) {
      if (!expected[field].isInt64() || expected[field].asInt64() < 0) {
        throw std::invalid_argument{"Expected a nonnegative card count"};
      }
      counts.emplace(Uuid::fromString(field), expected[field].asInt64());
    }
    return toJson(templateService_.editTemplate(id, readTemplateDraft(body), readTypeRevision(body), counts));
  });
}

void ApiController::renameTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    return toJson(templateService_.renameTemplate(id, readName(body)));
  });
}

void ApiController::deleteTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k204NoContent, [this, id, body = requestBody(request), hasBody = !request->body().empty()] {
    if (!hasBody) {
      templateService_.deleteTemplate(id);
    } else {
      requireObject(body);
      if (!body["expectedCardCount"].isInt64() || body["expectedCardCount"].asInt64() < 0) {
        throw std::invalid_argument{"Expected a nonnegative card count"};
      }
      templateService_.deleteTemplate(id, body["expectedCardCount"].asInt64(), readTypeRevision(body));
    }
    return Json::Value{};
  });
}

void ApiController::duplicateTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k201Created, [this, id, body = requestBody(request)] {
    requireObject(body);
    return toJson(templateService_.duplicateTemplate(id, readName(body)));
  });
}

void ApiController::previewFieldRemoval(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    if (!body["fieldIds"].isArray()) throw std::invalid_argument{"Expected an array of field UUIDs"};
    std::vector<Uuid> fields;
    for (const auto& field : body["fieldIds"]) {
      if (!field.isString()) throw std::invalid_argument{"Expected a field UUID"};
      fields.push_back(Uuid::fromString(field.asString()));
    }
    Json::Value result{Json::objectValue};
    for (const auto& [field, count] : templateService_.previewFieldRemoval(id, readTypeRevision(body), fields)) {
      result[field.toString()] = Json::Int64{count};
    }
    return result;
  });
}

void ApiController::reorderFieldsForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback,
                                  std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    if (!body["fieldIds"].isArray()) throw std::invalid_argument{"Expected fieldIds to be an array"};
    std::vector<Uuid> fieldIds;
    for (const auto& fieldId : body["fieldIds"]) {
      if (!fieldId.isString()) throw std::invalid_argument{"Field IDs must be UUID strings"};
      fieldIds.push_back(Uuid::fromString(fieldId.asString()));
    }
    return toJson(templateService_.reorderFields(id, fieldIds));
  });
}

void ApiController::setFrontFieldsForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback,
                                         std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    if (!body["fieldIds"].isArray()) throw std::invalid_argument{"Expected fieldIds to be an array"};
    std::vector<Uuid> fieldIds;
    for (const auto& fieldId : body["fieldIds"]) {
      if (!fieldId.isString()) throw std::invalid_argument{"Field IDs must be UUID strings"};
      fieldIds.push_back(Uuid::fromString(fieldId.asString()));
    }
    return toJson(templateService_.setFrontFields(id, std::move(fieldIds)));
  });
}

void ApiController::setSortFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback,
                                 std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    if (!body["fieldId"].isString()) throw std::invalid_argument{"Expected a fieldId UUID string"};
    return toJson(templateService_.setSortField(id, Uuid::fromString(body["fieldId"].asString())));
  });
}

void ApiController::getAllCardsOfTemplate(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    return toJson(cardService_.getCardsByTemplateId(id));
  });
}

void ApiController::getAllFieldsForTemplate(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    return toJson(templateService_.getTemplateById(id).getFieldDefinitions());
  });
}

void ApiController::createFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k201Created, [this, id, body = requestBody(request)] {
    requireObject(body);
    return toJson(templateService_.createField(id, readName(body)));
  });
}

void ApiController::renameFieldForTemplate(const drogon::HttpRequestPtr& request, Callback&& callback,
                                std::int64_t id, std::string fieldId) const {
  enqueue(std::move(callback), drogon::k200OK,
          [this, id, fieldId = std::move(fieldId), body = requestBody(request)] {
    requireObject(body);
    return toJson(templateService_.renameField(id, Uuid::fromString(fieldId), readName(body)));
  });
}

void ApiController::deleteFieldForTemplate(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id, std::string fieldId) const {
  enqueue(std::move(callback), drogon::k204NoContent, [this, id, fieldId = std::move(fieldId)] {
    templateService_.deleteField(id, Uuid::fromString(fieldId));
    return Json::Value{};
  });
}

void ApiController::getAllDecks(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, params = request->getParameters()] {
    bool includeEmptyDefault = true;
    if (const auto parameter = params.find("includeEmptyDefault"); parameter != params.end()) {
      if (parameter->second != "true" && parameter->second != "false") {
        throw std::invalid_argument{"Expected includeEmptyDefault=true or false"};
      }
      includeEmptyDefault = parameter->second == "true";
    }
    Json::Value result{Json::arrayValue};
    for (const auto& deck : deckService_.getAllDecks(includeEmptyDefault)) {
      result.append(toJson(deck));
    }
    return result;
  });
}

void ApiController::createDeck(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k201Created, [this, body = requestBody(request)] {
    requireObject(body);
    return toJson(deckService_.createDeck(readName(body), readOptionalString(body, "icon").value_or("")));
  });
}

void ApiController::getDeckReviewCounts(const drogon::HttpRequestPtr&, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this] {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    Json::Value result{Json::objectValue};
    for (const auto& [id, counts] : reviewService_.getDeckReviewCounts(now)) {
      result[std::to_string(id)] = toJson(counts);
    }
    return result;
  });
}

void ApiController::getReviewCountsForDeck(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    return toJson(reviewService_.getDeckReviewCounts(now, id).at(id));
  });
}

void ApiController::getDeck(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    return toJson(deckService_.getDeckById(id));
  });
}

void ApiController::editDeck(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    return toJson(deckService_.editDeck(id, readOptionalString(body, "name"), readOptionalString(body, "icon")));
  });
}

void ApiController::deleteDeck(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k204NoContent, [this, id] {
    deckService_.deleteDeck(id);
    return Json::Value{};
  });
}

void ApiController::getDeckOptions(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    return toJson(deckService_.getDeckOptions(id));
  });
}

void ApiController::editDeckOptions(const drogon::HttpRequestPtr& request, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id, body = requestBody(request)] {
    requireObject(body);
    std::optional<std::int32_t> newCardsPerDay, maximumReviewsPerDay;
    for (const auto& key : body.getMemberNames()) {
      const auto& value = body[key];
      if (!value.isIntegral() || !value.isInt() || value.asInt() < 0) {
        throw std::invalid_argument{"Daily limits must be nonnegative integers"};
      }
      if (key == "newCardsPerDay") newCardsPerDay = value.asInt();
      else if (key == "maximumReviewsPerDay") maximumReviewsPerDay = value.asInt();
      else throw std::invalid_argument{"Unknown or read-only deck option"};
    }
    return toJson(deckService_.editDeckOptions(id, newCardsPerDay, maximumReviewsPerDay));
  });
}

void ApiController::getAllCardsInDeck(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    return toJson(cardService_.getCardsByDeckId(id));
  });
}

void ApiController::getNextCardInDeck(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    if (id <= 0) throw std::invalid_argument{"Deck ID must be positive"};
    deckService_.getDeckById(id);
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto card = reviewService_.getNextCard(id, now);
    return card ? toJson(*card) : Json::Value{};
  });
}

Json::Value ApiController::reviewBatch(std::int64_t deckId, TimestampSecs now, std::optional<Uuid> displayedCard,
                                      const Json::Value& cachedCards, std::optional<Uuid> reviewedCard) const {
  auto cards = reviewService_.getReviewBatch(deckId, now, 11, displayedCard);
  Json::Value result;
  result["currentId"] = cards.empty() ? Json::Value{} : Json::Value{cards.front().getId().toString()};
  result["nextId"] = cards.size() < 2 ? Json::Value{} : Json::Value{cards[1].getId().toString()};
  // Keep the freshly rescheduled repeat in a spare cache slot. The next ID
  // above still comes exclusively from eligible cards.
  if (reviewedCard && !cards.empty() && cards.size() < 11
      && std::ranges::find(cards, *reviewedCard, &cards::Card::getId) == cards.end()) {
    try {
      auto repeat = cardService_.getCardById(*reviewedCard);
      if (repeat.getDeckId() == deckId && repeat.getReviewPhase() == review::ReviewPhase::Learning) {
        cards.push_back(std::move(repeat));
      }
    } catch (const std::out_of_range&) {
      // A replayed receipt can refer to a card that is no longer available.
    }
  }
  result["cards"] = Json::Value{Json::arrayValue};
  result["templates"] = Json::Value{Json::arrayValue};
  result["intervals"] = Json::Value{Json::objectValue};
  std::set<std::int64_t> templates;
  Json::StreamWriterBuilder writer;
  writer["indentation"] = "";
  writer["precision"] = 17;
  for (const auto& card : cards) {
    const auto id = card.getId().toString();
    auto content = toJson(card);
    // This token only avoids retransmitting identical display data. Review writes
    // use the actual card state and their own preconditions.
    const auto version = std::to_string(std::hash<std::string>{}(Json::writeString(writer, content)));
    Json::Value entry;
    entry["id"] = id;
    entry["version"] = version;
    if (cachedCards[id] != Json::Value{version}) entry["card"] = std::move(content);
    result["cards"].append(std::move(entry));
    if (templates.insert(card.getTemplateId()).second) {
      result["templates"].append(toJson(templateService_.getTemplateById(card.getTemplateId())));
    }
    if (result["currentId"] == Json::Value{id} || result["nextId"] == Json::Value{id}) {
      Json::Value estimates{Json::arrayValue};
      for (const auto& estimate : reviewService_.calculateIntervals(card.getId(), now)) estimates.append(toJson(estimate));
      result["intervals"][id] = std::move(estimates);
    }
  }
  result["progress"] = toJson(reviewService_.getDeckReviewCounts(now, deckId).at(deckId));
  return result;
}

void ApiController::getReviewBatch(const drogon::HttpRequestPtr&, Callback&& callback, std::int64_t id) const {
  enqueue(std::move(callback), drogon::k200OK, [this, id] {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    return reviewBatch(id, now, std::nullopt, Json::Value{Json::objectValue});
  });
}

void ApiController::submitReview(const drogon::HttpRequestPtr& request, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this, body = requestBody(request)] {
    requireObject(body);

    if (!body["cardId"].isString()) {
      throw std::invalid_argument{"Expected a cardId UUID string"};
    }

    if (!body["grade"].isInt() || body["grade"].asInt() < 1 || body["grade"].asInt() > 4) {
      throw std::invalid_argument{"Expected an integer grade from 1 (Again) to 4 (Easy)"};
    }

    std::optional<review::ReviewPrecondition> precondition;
    if (body.isMember("expectedLastReviewDate")) {
      const auto& date = body["expectedLastReviewDate"];
      if (!date.isNull() && !date.isInt64()) {
        throw std::invalid_argument{"Expected expectedLastReviewDate to be null or Unix seconds"};
      }
      precondition.emplace();
      if (!date.isNull()) {
        precondition->lastReviewDate = TimestampSecs{std::chrono::seconds{date.asInt64()}};
      }
    }

    const auto grade{static_cast<review::Grade>(body["grade"].asInt())};
    const auto reviewDate{std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())};

    const auto expectedDeckId = body.isMember("expectedDeckId")
      ? std::optional{readId(body, "expectedDeckId")} : std::nullopt;
    const auto reviewIdText = readOptionalString(body, "reviewId");
    const auto reviewId = reviewIdText ? std::optional{Uuid::fromString(*reviewIdText)} : std::nullopt;
    const auto displayedText = readOptionalString(body, "displayedCardId");
    const auto displayedCard = displayedText ? std::optional{Uuid::fromString(*displayedText)} : std::nullopt;
    if (body.isMember("cachedCards")
        && (!body["cachedCards"].isObject() || body["cachedCards"].size() > 11 || !expectedDeckId)) {
      throw std::invalid_argument{"Expected a deck and at most eleven cached cards"};
    }
    const auto cardId = Uuid::fromString(body["cardId"].asString());
    const auto outcome = reviewService_.submitReview(cardId, reviewDate, grade,
                                                    precondition, expectedDeckId, reviewId);
    Json::Value result;
    if (outcome.replayed) {
      result["grade"] = static_cast<Json::UInt>(outcome.grade);
      result["reviewDate"] = Json::Int64{outcome.reviewDate.time_since_epoch().count()};
      result["replayed"] = true;
    } else {
      result = toJson(outcome);
    }
    result["completedPhase"] = outcome.completedPhase ? Json::Value{static_cast<Json::Int>(*outcome.completedPhase)} : Json::Value{};
    if (body.isMember("cachedCards")) {
      result["batch"] = reviewBatch(*expectedDeckId, reviewDate, displayedCard, body["cachedCards"], cardId);
    }
    return result;
  });
}

void ApiController::getAllTags(const drogon::HttpRequestPtr&, Callback&& callback) const {
  enqueue(std::move(callback), drogon::k200OK, [this] {
    Json::Value result{Json::arrayValue};
    for (const auto& tag : cardService_.getTags()) result.append(tag);
    return result;
  });
}

void ApiController::enqueue(Callback callback, drogon::HttpStatusCode status,
                              std::function<Json::Value()> operation) const {
  worker_.queueInLoop([callback = std::move(callback), status, operation = std::move(operation)] {
    try {
      const auto body = operation();
      if (status == drogon::k204NoContent) {
        auto response = drogon::HttpResponse::newHttpResponse();
        response->setStatusCode(status);
        callback(response);
      } else {
        respond(callback, status, body);
      }
    } catch (const std::invalid_argument& exception) {
      error(callback, drogon::k400BadRequest, exception.what());
    } catch (const std::out_of_range& exception) {
      error(callback, drogon::k404NotFound, exception.what());
    } catch (const cards::TemplateConflict& exception) {
      error(callback, drogon::k409Conflict, exception.what());
    } catch (const review::ReviewLimitError& exception) {
      error(callback, drogon::k409Conflict, exception.what());
    } catch (const review::ReviewTooSoonError& exception) {
      error(callback, drogon::k429TooManyRequests, exception.what());
    } catch (const review::StaleReviewError& exception) {
      error(callback, drogon::k409Conflict, exception.what());
    } catch (const std::exception& exception) {
      LOG_ERROR << exception.what();
      error(callback, drogon::k500InternalServerError, "Could not complete request");
    }
  });
}

}
