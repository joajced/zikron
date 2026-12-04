#pragma once

#include <zikron/cards/Template.hpp>

namespace zikron::persistence {

class SqliteDatabase;
class SqliteTransaction;

class TemplateRepository {
public:
  enum class SaveError { None, FieldInUse, Protected, Conflict, Invalid, Database };
  using FieldCounts = std::map<Uuid, std::int64_t>;

  // The database must outlive this repository.
  explicit TemplateRepository(SqliteDatabase& database) noexcept;

  TemplateRepository(const TemplateRepository&) = delete;
  TemplateRepository& operator=(const TemplateRepository&) = delete;

  bool saveTemplate(cards::Template& definition, const FieldCounts* expectedFieldLoss = nullptr);
  FieldCounts countFieldContent(std::int64_t id, const std::vector<Uuid>& fields);
  std::map<std::int64_t, std::int64_t> countCardsByTemplate();
  std::optional<cards::Template> findTemplateById(std::int64_t id);
  std::optional<cards::Template> findTemplateById(std::int64_t id, const SqliteTransaction& transaction);
  std::vector<cards::Template> findAllTemplates();
  bool deleteTemplate(std::int64_t id, std::optional<std::int64_t> expectedCardCount = {},
                      std::string_view revision = {});
  const std::string& getLastError() const noexcept;
  SaveError getLastSaveError() const noexcept;

private:
  SqliteDatabase& database_;
  std::string lastError_;
  SaveError lastSaveError_;
};

}
