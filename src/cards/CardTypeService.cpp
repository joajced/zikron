#include <zikron/cards/CardTypeService.hpp>

namespace zikron::cards {

void CardTypeService::renameField(CardType& cardType, const Uuid& fieldId, std::string name) {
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
