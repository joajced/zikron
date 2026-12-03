#include <zikron/cards/TemplateService.hpp>

namespace zikron::cards {
namespace {

void validateName(std::string_view name) {
  if (name.find_first_not_of(" \t\n\r\f\v") == std::string_view::npos) {
    throw std::invalid_argument{"Names must not be blank"};
  }
}

void applyDraft(Template& type, TemplateDraft draft) {
  if (draft.fields.empty()) throw std::invalid_argument{"Add at least one field"};
  if (draft.sortFieldPosition >= draft.fields.size()) throw std::invalid_argument{"Choose a sort field"};
  std::vector<FieldDefinition> definitions;
  for (auto& field : draft.fields) {
    if (field.id && std::ranges::find(type.getFieldDefinitions(), *field.id, &FieldDefinition::id)
                    == type.getFieldDefinitions().end()) {
      throw std::invalid_argument{"Field does not belong to this template"};
    }
    definitions.push_back({field.id ? *field.id : Uuid::generateV4(), std::move(field.name)});
  }
  std::vector<Uuid> front;
  for (const auto position : draft.frontFieldPositions) {
    if (position >= definitions.size()) throw std::invalid_argument{"Invalid front field"};
    front.push_back(definitions[position].id);
  }
  type.setName(std::move(draft.name));
  type.setSortFieldId(definitions[draft.sortFieldPosition].id);
  type.setFrontFieldIds(std::move(front));
  type.setFieldDefinitions(std::move(definitions));
}

}

TemplateService::TemplateService(persistence::TemplateRepository& repository) noexcept
  : repository_{repository}
{}

Template TemplateService::createTemplate(std::string name, std::vector<std::string> fieldNames) {
  validateName(name);
  std::set<std::string> names;
  std::vector<FieldDefinition> definitions;
  for (auto& fieldName : fieldNames) {
    validateName(fieldName);
    if (!names.insert(fieldName).second) {
      throw std::invalid_argument{"Field names must be unique within a template"};
    }
    definitions.push_back({Uuid::generateV4(), std::move(fieldName)});
  }
  Template type{std::move(name)};
  if (!definitions.empty()) type.setSortFieldId(definitions.front().id);
  type.setFieldDefinitions(std::move(definitions));
  save(type);
  return type;
}

void TemplateService::save(Template& type, const persistence::TemplateRepository::FieldCounts* expectedFieldLoss) {
  if (repository_.saveTemplate(type, expectedFieldLoss)) return;
  using Error = persistence::TemplateRepository::SaveError;
  switch (repository_.getLastSaveError()) {
    case Error::FieldInUse:
    case Error::Invalid:
    case Error::Protected:
      throw std::invalid_argument{repository_.getLastError()};
    case Error::Conflict:
      throw TemplateConflict{repository_.getLastError()};
    default:
      throw std::runtime_error{repository_.getLastError()};
  }
}

Template TemplateService::createTemplate(TemplateDraft draft) {
  Template type;
  applyDraft(type, std::move(draft));
  save(type);
  return type;
}

Template TemplateService::editTemplate(std::int64_t id, TemplateDraft draft, std::string_view revision,
                                      const persistence::TemplateRepository::FieldCounts& expectedFieldLoss) {
  auto type = getTemplateById(id);
  if (type.getRevision() != revision) throw TemplateConflict{"This template changed. Reload it before saving."};
  applyDraft(type, std::move(draft));
  save(type, &expectedFieldLoss);
  return type;
}

Template TemplateService::duplicateTemplate(std::int64_t id, std::string name) {
  const auto source = getTemplateById(id);
  if (source.getFieldDefinitions().empty()) return createTemplate(std::move(name), {});
  TemplateDraft draft{std::move(name), {}, 0, {}};
  for (const auto& field : source.getFieldDefinitions()) {
    const auto position = draft.fields.size();
    draft.fields.push_back({std::nullopt, field.name});
    if (field.id == source.getSortFieldId()) draft.sortFieldPosition = position;
    if (std::ranges::contains(source.getFrontFieldIds(), field.id)) draft.frontFieldPositions.push_back(position);
  }
  return createTemplate(std::move(draft));
}

persistence::TemplateRepository::FieldCounts TemplateService::previewFieldRemoval(std::int64_t id,
    std::string_view revision, const std::vector<Uuid>& fields) {
  const auto type = getTemplateById(id);
  if (type.getRevision() != revision) throw TemplateConflict{"This template changed. Reload it before saving."};
  for (const auto& field : fields) {
    if (std::ranges::find(type.getFieldDefinitions(), field, &FieldDefinition::id) == type.getFieldDefinitions().end()) {
      throw std::invalid_argument{"Field does not belong to this template"};
    }
  }
  return repository_.countFieldContent(id, fields);
}

std::map<std::int64_t, std::int64_t> TemplateService::countCardsByTemplate() {
  return repository_.countCardsByTemplate();
}

Template TemplateService::getTemplateById(std::int64_t templateId) {
  if (templateId <= 0) throw std::invalid_argument{"Template ID must be positive"};
  auto type = repository_.findTemplateById(templateId);
  if (!type) throw std::out_of_range{"Template does not exist"};
  return std::move(*type);
}

Template TemplateService::renameTemplate(std::int64_t templateId, std::string name) {
  validateName(name);
  auto type = getTemplateById(templateId);
  type.setName(std::move(name));
  save(type);
  return type;
}

void TemplateService::deleteTemplate(std::int64_t templateId, std::optional<std::int64_t> expectedCardCount,
                                     std::string_view revision) {
  if (templateId <= 0) throw std::invalid_argument{"Template ID must be positive"};
  if (!repository_.deleteTemplate(templateId, expectedCardCount, revision)) throw std::out_of_range{"Template does not exist"};
}

Template TemplateService::createField(std::int64_t templateId, std::string name) {
  validateName(name);
  auto type = getTemplateById(templateId);
  auto definitions = type.getFieldDefinitions();

  if (std::ranges::any_of(definitions, [&](const auto& field) { return field.name == name; })) {
    throw std::invalid_argument{"Field names must be unique within a template"};
  }

  definitions.push_back({Uuid::generateV4(), std::move(name)});
  if (!type.getSortFieldId()) type.setSortFieldId(definitions.front().id);
  type.setFieldDefinitions(std::move(definitions));
  save(type);
  return type;
}

void TemplateService::deleteField(std::int64_t templateId, const Uuid& fieldId) {
  auto type = getTemplateById(templateId);
  auto definitions = type.getFieldDefinitions();
  const auto field = std::ranges::find(definitions, fieldId, &FieldDefinition::id);
  if (field == definitions.end()) throw std::out_of_range{"Field does not belong to the template"};

  definitions.erase(field);
  auto frontFields = type.getFrontFieldIds();
  std::erase(frontFields, fieldId);
  type.setFrontFieldIds(std::move(frontFields));
  if (type.getSortFieldId() == fieldId) {
    type.setSortFieldId(definitions.empty() ? std::optional<Uuid>{} : definitions.front().id);
  }
  type.setFieldDefinitions(std::move(definitions));

  save(type);
}

Template TemplateService::renameField(std::int64_t templateId, const Uuid& fieldId, std::string name) {
  auto type = getTemplateById(templateId);
  renameField(type, fieldId, std::move(name));
  save(type);
  return type;
}

void TemplateService::renameField(Template& definition, const Uuid& fieldId, std::string name) {
  validateName(name);
  auto definitions = definition.getFieldDefinitions();
  auto field = std::ranges::find(definitions, fieldId, &FieldDefinition::id);
  if (field == definitions.end()) throw std::out_of_range{"Field does not belong to the template"};
  if (std::ranges::any_of(definitions, [&](const auto& other) {
        return other.id != fieldId && other.name == name;
      })) {
    throw std::invalid_argument{"Field names must be unique within a template"};
  }
  field->name = std::move(name);
  definition.setFieldDefinitions(std::move(definitions));
}

Template TemplateService::reorderFields(std::int64_t templateId, const std::vector<Uuid>& fieldIds) {
  auto type = getTemplateById(templateId);
  const auto& existing = type.getFieldDefinitions();
  if (fieldIds.size() != existing.size()) {
    throw std::invalid_argument{"Field order must contain every definition exactly once"};
  }
  std::set<Uuid> seen;
  std::vector<FieldDefinition> ordered;
  for (const auto& id : fieldIds) {
    const auto field = std::ranges::find(existing, id, &FieldDefinition::id);
    if (field == existing.end() || !seen.insert(id).second) {
      throw std::invalid_argument{"Field order must contain every definition exactly once"};
    }
    ordered.push_back(*field);
  }
  type.setFieldDefinitions(std::move(ordered));
  save(type);
  return type;
}

Template TemplateService::setSortField(std::int64_t templateId, const Uuid& fieldId) {
  auto type = getTemplateById(templateId);
  if (std::ranges::find(type.getFieldDefinitions(), fieldId, &FieldDefinition::id)
      == type.getFieldDefinitions().end()) {
    throw std::invalid_argument{"Sort field must belong to the template"};
  }
  type.setSortFieldId(fieldId);
  save(type);
  return type;
}


Template TemplateService::setFrontFields(std::int64_t templateId, std::vector<Uuid> fieldIds) {
  auto type = getTemplateById(templateId);
  std::set<Uuid> seen;
  for (const auto& id : fieldIds) {
    if (std::ranges::find(type.getFieldDefinitions(), id, &FieldDefinition::id)
        == type.getFieldDefinitions().end() || !seen.insert(id).second) {
      throw std::invalid_argument{"Front field IDs must be unique and belong to the template"};
    }
  }
  type.setFrontFieldIds(std::move(fieldIds));
  save(type);
  return type;
}

std::vector<Template> TemplateService::getAllTemplates() { return repository_.findAllTemplates(); }
}