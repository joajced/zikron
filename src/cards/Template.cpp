#include <zikron/cards/Template.hpp>

namespace zikron::cards {

Template::Template(std::string name)
  : id_{0}
  , name_{std::move(name)}
  , builtIn_{false}
{}

Template::Template(std::int64_t id, std::string name,
                   std::vector<FieldDefinition> fieldDefinitions, std::optional<Uuid> sortFieldId,
                   std::vector<Uuid> frontFieldIds, bool builtIn, std::string revision)
  : id_{id}
  , name_{std::move(name)}
  , fieldDefinitions_{std::move(fieldDefinitions)}
  , sortFieldId_{sortFieldId}
  , frontFieldIds_{std::move(frontFieldIds)}
  , builtIn_{builtIn}
  , revision_{std::move(revision)}
{}

std::int64_t Template::getId() const noexcept {
  return id_;
}

const std::string& Template::getName() const noexcept {
  return name_;
}

const std::vector<FieldDefinition>& Template::getFieldDefinitions() const noexcept {
  return fieldDefinitions_;
}

std::optional<Uuid> Template::getSortFieldId() const noexcept {
  return sortFieldId_;
}

const std::vector<Uuid>& Template::getFrontFieldIds() const noexcept {
  return frontFieldIds_;
}

void Template::setFrontFieldIds(std::vector<Uuid> fieldIds) {
  frontFieldIds_ = std::move(fieldIds);
}

bool Template::isBuiltIn() const noexcept {
  return builtIn_;
}

const std::string& Template::getRevision() const noexcept {
  return revision_;
}

void Template::setName(std::string name) {
  name_ = std::move(name);
}

void Template::setFieldDefinitions(std::vector<FieldDefinition> fieldDefinitions) {
  fieldDefinitions_ = std::move(fieldDefinitions);
}

void Template::setSortFieldId(std::optional<Uuid> fieldId) {
  sortFieldId_ = fieldId;
}

}