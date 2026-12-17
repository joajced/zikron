#pragma once

#include <zikron/cards/Template.hpp>
#include <zikron/persistence/TemplateRepository.hpp>

namespace zikron::cards {

struct TemplateDraft {
  struct Field { std::optional<Uuid> id; std::string name; };
  std::string name;
  std::vector<Field> fields;
  std::size_t sortFieldPosition;
  std::vector<std::size_t> frontFieldPositions;
};

class TemplateService {
public:
  explicit TemplateService(persistence::TemplateRepository& repository) noexcept;
  Template createTemplate(std::string name, std::vector<std::string> fieldNames);
  Template createTemplate(TemplateDraft draft);
  Template editTemplate(std::int64_t id, TemplateDraft draft, std::string_view revision,
                       const persistence::TemplateRepository::FieldCounts& expectedFieldLoss);
  Template duplicateTemplate(std::int64_t id, std::string name);
  persistence::TemplateRepository::FieldCounts previewFieldRemoval(std::int64_t id, std::string_view revision,
                                                                    const std::vector<Uuid>& fields);
  std::map<std::int64_t, std::int64_t> countCardsByTemplate();
  std::vector<Template> getAllTemplates();
  Template getTemplateById(std::int64_t templateId);
  Template renameTemplate(std::int64_t templateId, std::string name);
  void deleteTemplate(std::int64_t templateId, std::optional<std::int64_t> expectedCardCount = {},
                      std::string_view revision = {});
  Template createField(std::int64_t templateId, std::string name);
  void deleteField(std::int64_t templateId, const Uuid& fieldId);
  /** @brief Reorder all definitions without changing their IDs or card contents. */
  Template reorderFields(std::int64_t templateId, const std::vector<Uuid>& fieldIds);
  /** @brief Select the field whose content supplies each card's sorting value. */
  Template setSortField(std::int64_t templateId, const Uuid& fieldId);
  Template setFrontFields(std::int64_t templateId, std::vector<Uuid> fieldIds);
  Template renameField(std::int64_t templateId, const Uuid& fieldId, std::string name);

  /**
   * @brief Rename a field while preserving its UUID and existing card values.
   * @throws std::out_of_range if the field is not part of this type.
   * @throws std::invalid_argument if field names would not be unique.
   */
  static void renameField(Template& definition, const Uuid& fieldId, std::string name);

private:
  void save(Template& type, const persistence::TemplateRepository::FieldCounts* expectedFieldLoss = nullptr);
  persistence::TemplateRepository& repository_;
};

}
