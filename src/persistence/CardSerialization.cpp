#include "CardSerialization.hpp"
#include <libxml/HTMLparser.h>
#include <libxml/tree.h>

namespace zikron::persistence::serialization {
namespace {

void validateMemory(const review::MemoryState& state) {
  if (!std::isfinite(state.s_long) || !std::isfinite(state.s_short) || !std::isfinite(state.d)
      || state.s_long <= 0 || state.s_short <= 0 || state.d < 1 || state.d > 10) {
    throw std::invalid_argument{"Invalid memory state"};
  }
}

bool blockElement(std::string_view name) {
  constexpr std::array names{
    "address", "article", "aside", "blockquote", "br", "dd", "div", "dl", "dt",
    "fieldset", "figcaption", "figure", "footer", "form", "h1", "h2", "h3",
    "h4", "h5", "h6", "header", "hr", "li", "main", "nav", "ol", "p", "pre",
    "section", "table", "td", "th", "tr", "ul"};
  return std::ranges::find(names, name) != names.end();
}

void appendText(const xmlNode* node, std::string& text) {
  for (; node; node = node->next) {
    if (node->type == XML_TEXT_NODE || node->type == XML_CDATA_SECTION_NODE) {
      if (node->content) text += reinterpret_cast<const char*>(node->content);
    } else if (node->type == XML_ELEMENT_NODE) {
      const std::string_view name{reinterpret_cast<const char*>(node->name)};
      if (name == "script" || name == "style" || name == "head") continue;
      const bool block = blockElement(name);
      if (block) text += ' ';
      appendText(node->children, text);
      if (block) text += ' ';
    }
  }
}

}

std::string normalizeWhitespace(std::string_view text) {
  std::string result;
  bool space = false;
  for (std::size_t i = 0; i < text.size();) {
    const auto start = i;
    const auto first = static_cast<unsigned char>(text[i++]);
    std::uint32_t code = first;
    unsigned trailing = 0;
    if (first >= 0xF0) { code &= 0x07; trailing = 3; }
    else if (first >= 0xE0) { code &= 0x0F; trailing = 2; }
    else if (first >= 0xC0) { code &= 0x1F; trailing = 1; }
    while (trailing-- > 0 && i < text.size()) {
      code = (code << 6) | (static_cast<unsigned char>(text[i++]) & 0x3F);
    }
    const bool whitespace = (code >= 9 && code <= 13) || code == 0x20 || code == 0x85
      || code == 0xA0 || code == 0x1680 || (code >= 0x2000 && code <= 0x200A)
      || code == 0x2028 || code == 0x2029 || code == 0x202F || code == 0x205F || code == 0x3000;
    if (whitespace) {
      space = !result.empty();
    } else {
      if (space) result += ' ';
      space = false;
      result.append(text.substr(start, i - start));
    }
  }
  return result;
}

Json::Value parse(std::string_view text) {
  Json::CharReaderBuilder builder;
  builder["collectComments"] = false;
  builder["allowComments"] = false;
  builder["allowTrailingCommas"] = false;
  builder["failIfExtra"] = true;
  builder["rejectDupKeys"] = true;
  const std::unique_ptr<Json::CharReader> reader{builder.newCharReader()};
  Json::Value value;
  std::string errors;
  if (!reader->parse(text.data(), text.data() + text.size(), &value, &errors)) {
    throw std::invalid_argument{"Invalid stored JSON"};
  }
  return value;
}

std::string write(const Json::Value& value) {
  Json::StreamWriterBuilder builder;
  builder["indentation"] = "";
  builder["precision"] = 17;
  return Json::writeString(builder, value);
}

Json::Value fieldsToJson(const std::map<Uuid, std::string>& fields) {
  Json::Value value{Json::objectValue};
  for (const auto& [id, html] : fields) value[id.toString()] = html;
  return value;
}

std::map<Uuid, std::string> fieldsFromJson(const Json::Value& value) {
  if (!value.isObject()) throw std::invalid_argument{"Fields must be a JSON object"};
  std::map<Uuid, std::string> fields;
  for (auto field = value.begin(); field != value.end(); ++field) {
    if (!field->isString()) throw std::invalid_argument{"Field content must be a string"};
    if (!fields.emplace(Uuid::fromString(field.name()), field->asString()).second) {
      throw std::invalid_argument{"Duplicate field UUID"};
    }
  }
  return fields;
}

Json::Value tagsToJson(const std::set<std::string>& tags) {
  Json::Value value{Json::arrayValue};
  for (const auto& tag : tags) value.append(tag);
  return value;
}

std::set<std::string> tagsFromJson(const Json::Value& value) {
  if (!value.isArray()) throw std::invalid_argument{"Tags must be a JSON array"};
  std::set<std::string> tags;
  for (const auto& tag : value) {
    if (!tag.isString()) throw std::invalid_argument{"Tags must be strings"};
    tags.insert(tag.asString());
  }
  return tags;
}

Json::Value memoryToJson(const review::MemoryState& state) {
  validateMemory(state);
  Json::Value value{Json::objectValue};
  value["s_long"] = state.s_long;
  value["s_short"] = state.s_short;
  value["d"] = state.d;
  return value;
}

review::MemoryState memoryFromJson(const Json::Value& value) {
  if (!value.isObject() || value.size() != 3 || !value["s_long"].isNumeric()
      || !value["s_short"].isNumeric() || !value["d"].isNumeric()) {
    throw std::invalid_argument{"Memory state must contain s_long, s_short and d"};
  }
  review::MemoryState state{value["s_long"].asDouble(), value["s_short"].asDouble(), value["d"].asDouble()};
  validateMemory(state);
  return state;
}

std::string plainFieldText(std::string_view value) {
  if (value.empty()) return {};
  std::string html;
  for (const char ch : value) {
    if (ch == '\0') html += "\xEF\xBF\xBD";
    else html += ch;
  }
  if (html.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    throw std::invalid_argument{"Field content is too large"};
  }
  const std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)> document{
    htmlReadMemory(html.data(), static_cast<int>(html.size()), nullptr, "UTF-8",
                   HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET), xmlFreeDoc};
  if (!document) throw std::runtime_error{"Cannot parse field HTML"};
  std::string text;
  appendText(xmlDocGetRootElement(document.get()), text);
  return normalizeWhitespace(text);
}

std::string sortField(const std::map<Uuid, std::string>& fields, std::optional<Uuid> fieldId) {
  if (!fieldId) return {};
  const auto field = fields.find(*fieldId);
  return field == fields.end() ? std::string{} : plainFieldText(field->second);
}

}