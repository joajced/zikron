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
  std::map<Uuid, std::string> definitions;
  for (auto& fieldName : fieldNames) {
    validateName(fieldName);
    if (!names.insert(fieldName).second) {
      throw std::invalid_argument{"Field names must be unique within a card type"};
    }
    definitions.emplace(Uuid::generateV4(), std::move(fieldName));
  }
  CardType type{std::move(name)};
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
  definitions.at(fieldId) = std::move(name);

  std::set<std::string> names;
  for (const auto& [id, fieldName] : definitions) {
    if (!names.insert(fieldName).second) {
      throw std::invalid_argument{"Field names must be unique within a card type"};
    }
  }
  cardType.setFieldDefinitions(std::move(definitions));
}

}
