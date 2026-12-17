#pragma once

#include <json/json.h>
#include <zikron/cards/Card.hpp>

namespace zikron::persistence::serialization {

std::string normalizeWhitespace(std::string_view text);
std::string plainFieldText(std::string_view value);
Json::Value parse(std::string_view text);
std::string write(const Json::Value& value);
Json::Value fieldsToJson(const std::map<Uuid, std::string>& fields);
std::map<Uuid, std::string> fieldsFromJson(const Json::Value& value);
Json::Value tagsToJson(const std::set<std::string>& tags);
std::set<std::string> tagsFromJson(const Json::Value& value);
Json::Value memoryToJson(const review::MemoryState& state);
review::MemoryState memoryFromJson(const Json::Value& value);

/**
 * @brief Extract a normalized text sorting value without modifying the stored HTML.
 */
std::string sortField(const std::map<Uuid, std::string>& fields, std::optional<Uuid> fieldId);

}