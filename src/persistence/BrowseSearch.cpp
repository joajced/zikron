#include "CardSerialization.hpp"
#include "BrowseSearch.hpp"
#include <sqlite3.h>
#include <utf8proc.h>

namespace zikron::persistence::browse_search {
namespace {

std::string foldCase(std::string_view text) {
  if (text.empty()) return {};
  utf8proc_uint8_t* result{};
  const auto length = utf8proc_map(reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
    static_cast<utf8proc_ssize_t>(text.size()), &result,
    static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD));
  const std::unique_ptr<utf8proc_uint8_t, decltype(&std::free)> allocated{result, std::free};
  if (length == UTF8PROC_ERROR_NOMEM) throw std::bad_alloc{};
  if (length < 0) throw std::invalid_argument{"Browse text must be valid UTF-8"};
  return {reinterpret_cast<const char*>(allocated.get()), static_cast<std::size_t>(length)};
}

bool startsWithMark(std::string_view text) {
  if (text.empty()) return false;
  utf8proc_int32_t codePoint{};
  if (utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
                       static_cast<utf8proc_ssize_t>(text.size()), &codePoint) <= 0) return false;
  const auto category = utf8proc_category(codePoint);
  return category == UTF8PROC_CATEGORY_MN || category == UTF8PROC_CATEGORY_MC || category == UTF8PROC_CATEGORY_ME;
}

bool contains(std::string_view text, std::string_view phrase) {
  if (phrase.empty()) return true;
  auto offset = text.find(phrase);
  while (offset != std::string_view::npos) {
    // Composed text may still contain combining marks. Keep them attached to their base letter.
    if (!startsWithMark(text.substr(offset + phrase.size()))) return true;
    offset = text.find(phrase, offset + 1);
  }
  return false;
}

void containsSql(sqlite3_context* context, int, sqlite3_value** arguments) {
  const auto* text = sqlite3_value_text(arguments[0]);
  const auto* phrase = sqlite3_value_text(arguments[1]);
  if (!text || !phrase) {
    sqlite3_result_error_nomem(context);
    return;
  }
  sqlite3_result_int(context, contains(
    {reinterpret_cast<const char*>(text), static_cast<std::size_t>(sqlite3_value_bytes(arguments[0]))},
    {reinterpret_cast<const char*>(phrase), static_cast<std::size_t>(sqlite3_value_bytes(arguments[1]))}));
}

void foldCaseSql(sqlite3_context* context, int, sqlite3_value** arguments) {
  const auto* text = sqlite3_value_text(arguments[0]);
  if (!text) {
    sqlite3_result_error_nomem(context);
    return;
  }
  try {
    const auto key = foldCase(
      {reinterpret_cast<const char*>(text), static_cast<std::size_t>(sqlite3_value_bytes(arguments[0]))});
    sqlite3_result_text64(context, key.data(), key.size(), SQLITE_TRANSIENT, SQLITE_UTF8);
  } catch (const std::bad_alloc&) {
    sqlite3_result_error_nomem(context);
  } catch (const std::invalid_argument&) {
    // Keep imported text sortable even when it contains invalid UTF-8.
    sqlite3_result_value(context, arguments[0]);
  }
}

}

void registerFunctions(sqlite3* connection) {
  int result = sqlite3_create_function_v2(connection, "browse_contains", 2,
    SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_DIRECTONLY, nullptr, containsSql, nullptr, nullptr, nullptr);
  if (result != SQLITE_OK) throw SqliteError{result, sqlite3_errmsg(connection)};
  result = sqlite3_create_function_v2(connection, "browse_casefold", 1,
    SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_DIRECTONLY, nullptr, foldCaseSql, nullptr, nullptr, nullptr);
  if (result != SQLITE_OK) throw SqliteError{result, sqlite3_errmsg(connection)};
}

std::string normalize(std::string_view text) {
  return serialization::normalizeWhitespace(foldCase(text));
}

std::vector<Uuid> orderedFields(SqliteDatabase& database, std::int64_t templateId) {
  auto statement = database.prepare("SELECT id FROM template_fields WHERE template_id=?1 ORDER BY position");
  statement.bindInt64(1, templateId);
  std::vector<Uuid> ids;
  while (statement.step()) ids.push_back(Uuid::fromString(statement.columnText(0)));
  return ids;
}

std::string summarizeFields(const std::map<Uuid, std::string>& fields, std::span<const Uuid> fieldOrder) {
  std::string summary;
  for (const auto& fieldId : fieldOrder) {
    const auto text = serialization::sortField(fields, fieldId);
    if (text.empty()) continue;
    if (!summary.empty()) summary += " · ";
    summary += text;
  }
  return summary;
}

void store(SqliteDatabase& database, std::string_view id, std::string_view sortField,
           const std::map<Uuid, std::string>& fields, std::span<const Uuid> fieldOrder) {
  const auto answer = summarizeFields(fields, fieldOrder.empty() ? fieldOrder : fieldOrder.subspan(1));
  auto statement = database.prepare(R"sql(
    INSERT INTO card_browse_text (card_id, answer, search_sort_field, search_answer)
    VALUES (?1, ?2, ?3, ?4)
    ON CONFLICT(card_id) DO UPDATE SET answer=excluded.answer,
      search_sort_field=excluded.search_sort_field, search_answer=excluded.search_answer
  )sql");
  statement.bindText(1, id);
  statement.bindText(2, answer);
  statement.bindText(3, normalize(sortField));
  statement.bindText(4, normalize(answer));
  statement.execute();
}

void refresh(SqliteDatabase& database, std::optional<std::int64_t> templateId) {
  auto cards = database.prepare(templateId
    ? "SELECT id, template_id, sort_field, fields FROM cards WHERE template_id=?1 ORDER BY id"
    : "SELECT id, template_id, sort_field, fields FROM cards ORDER BY template_id, id");
  if (templateId) cards.bindInt64(1, *templateId);
  std::optional<std::int64_t> previousType;
  std::vector<Uuid> fieldOrder;
  while (cards.step()) {
    const auto type = cards.columnInt64(1);
    if (previousType != type) {
      fieldOrder = orderedFields(database, type);
      previousType = type;
    }
    const auto fields = serialization::fieldsFromJson(serialization::parse(cards.columnText(3)));
    store(database, cards.columnText(0), cards.columnText(2), fields, fieldOrder);
  }
}

std::string preview(std::string answer) {
  constexpr std::size_t limit{240};
  if (answer.size() <= limit) return answer;
  auto end = limit;
  while (end > 0 && (static_cast<unsigned char>(answer[end]) & 0xC0) == 0x80) --end;
  answer.resize(end);
  answer += "…";
  return answer;
}

}
