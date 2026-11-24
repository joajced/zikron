#include <zikron/cards/CardTypeService.hpp>

namespace zikron::cards {
namespace {

void validateName(std::string_view name) {
  if (name.find_first_not_of(" \t\n\r\f\v") == std::string_view::npos) {
    throw std::invalid_argument{"Names must not be blank"};
  }
}

}

CardTypeService::CardTypeService(persistence::CardTypeRepository& repository) noexcept
  : repository_{repository}
{}

CardType CardTypeService::createCardType(std::string name, std::vector<std::string> fieldNames) {
  validateName(name);
  std::set<std::string> names;
  std::vector<FieldDefinition> definitions;
  for (auto& fieldName : fieldNames) {
    validateName(fieldName);
    if (!names.insert(fieldName).second) {
      throw std::invalid_argument{"Field names must be unique within a card type"};
    }
    definitions.push_back({Uuid::generateV4(), std::move(fieldName)});
  }
  CardType type{std::move(name)};
  if (!definitions.empty()) type.setSortFieldId(definitions.front().id);
  type.setFieldDefinitions(std::move(definitions));
  if (!repository_.saveCardType(type)) throw std::runtime_error{repository_.getLastError()};
  return type;
}

CardType CardTypeService::getCardTypeById(std::int64_t cardTypeId) {
  if (cardTypeId <= 0) throw std::invalid_argument{"Card type ID must be positive"};
  auto type = repository_.findCardTypeById(cardTypeId);
  if (!type) throw std::out_of_range{"Card type does not exist"};
  return std::move(*type);
}

CardType CardTypeService::renameField(std::int64_t cardTypeId, const Uuid& fieldId, std::string name) {
  auto type = getCardTypeById(cardTypeId);
  renameField(type, fieldId, std::move(name));
  if (!repository_.saveCardType(type)) throw std::runtime_error{repository_.getLastError()};
  return type;
}

void CardTypeService::renameField(CardType& cardType, const Uuid& fieldId, std::string name) {
  validateName(name);
  auto definitions = cardType.getFieldDefinitions();
  auto field = std::ranges::find(definitions, fieldId, &FieldDefinition::id);
  if (field == definitions.end()) throw std::out_of_range{"Field does not belong to the card type"};
  if (std::ranges::any_of(definitions, [&](const auto& other) {
        return other.id != fieldId && other.name == name;
      })) {
    throw std::invalid_argument{"Field names must be unique within a card type"};
  }
  field->name = std::move(name);
  cardType.setFieldDefinitions(std::move(definitions));
}

CardType CardTypeService::reorderFields(std::int64_t cardTypeId, const std::vector<Uuid>& fieldIds) {
  auto type = getCardTypeById(cardTypeId);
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
  if (!repository_.saveCardType(type)) throw std::runtime_error{repository_.getLastError()};
  return type;
}

CardType CardTypeService::setSortField(std::int64_t cardTypeId, const Uuid& fieldId) {
  auto type = getCardTypeById(cardTypeId);
  if (std::ranges::find(type.getFieldDefinitions(), fieldId, &FieldDefinition::id)
      == type.getFieldDefinitions().end()) {
    throw std::invalid_argument{"Sort field must belong to the card type"};
  }
  type.setSortFieldId(fieldId);
  if (!repository_.saveCardType(type)) throw std::runtime_error{repository_.getLastError()};
  return type;
}


std::vector<CardType> CardTypeService::getAllCardTypes() { return repository_.findAllCardTypes(); }
}