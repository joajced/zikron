#pragma once

#include <zikron/Uuid.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence::browse_search {

std::string normalize(std::string_view text);
void registerFunctions(sqlite3* connection);

std::vector<Uuid> orderedFields(SqliteDatabase& database, std::int64_t cardTypeId);
void store(SqliteDatabase& database, std::string_view id, std::string_view sortField,
           const std::map<Uuid, std::string>& fields, std::span<const Uuid> orderedFields);
void refresh(SqliteDatabase& database, std::optional<std::int64_t> cardTypeId = std::nullopt);
std::string summarizeFields(const std::map<Uuid, std::string>& fields, std::span<const Uuid> fieldOrder);
std::string preview(std::string text);

}
