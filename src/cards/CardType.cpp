#include <zikron/cards/CardType.hpp>

namespace zikron::cards {

CardType::CardType(std::string name)
  : id_{0}
  , name_{std::move(name)}
{}

std::int64_t CardType::getId() const noexcept {
  return id_;
}

const std::string& CardType::getName() const noexcept {
  return name_;
}

const std::map<Uuid, std::string>& CardType::getFieldDefinitions() const noexcept {
  return fieldDefinitions_;
}

void CardType::setName(std::string name) {
  name_ = std::move(name);
}

void CardType::setFieldDefinitions(std::map<Uuid, std::string> fieldDefinitions) {
  fieldDefinitions_ = std::move(fieldDefinitions);
}

}
