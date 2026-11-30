#include <zikron/cards/CardType.hpp>

namespace zikron::cards {

CardType::CardType(std::string name)
  : id_{0}
  , name_{std::move(name)}
{}

CardType::CardType(std::int64_t id, std::string name,
                   std::vector<FieldDefinition> fieldDefinitions, std::optional<Uuid> sortFieldId,
                   std::vector<Uuid> frontFieldIds)
  : id_{id}
  , name_{std::move(name)}
  , fieldDefinitions_{std::move(fieldDefinitions)}
  , sortFieldId_{sortFieldId}
  , frontFieldIds_{std::move(frontFieldIds)}
{}

std::int64_t CardType::getId() const noexcept {
  return id_;
}

const std::string& CardType::getName() const noexcept {
  return name_;
}

const std::vector<FieldDefinition>& CardType::getFieldDefinitions() const noexcept {
  return fieldDefinitions_;
}

std::optional<Uuid> CardType::getSortFieldId() const noexcept {
  return sortFieldId_;
}

const std::vector<Uuid>& CardType::getFrontFieldIds() const noexcept {
  return frontFieldIds_;
}

void CardType::setFrontFieldIds(std::vector<Uuid> fieldIds) {
  frontFieldIds_ = std::move(fieldIds);
}

void CardType::setName(std::string name) {
  name_ = std::move(name);
}

void CardType::setFieldDefinitions(std::vector<FieldDefinition> fieldDefinitions) {
  fieldDefinitions_ = std::move(fieldDefinitions);
}

void CardType::setSortFieldId(std::optional<Uuid> fieldId) {
  sortFieldId_ = fieldId;
}

}