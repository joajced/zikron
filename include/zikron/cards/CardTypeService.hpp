#pragma once

#include <zikron/cards/CardType.hpp>

namespace zikron::cards {

class CardTypeService {
public:
  /**
   * @brief Rename a field while preserving its UUID and existing card values.
   * @throws std::out_of_range if the field is not part of this type.
   * @throws std::invalid_argument if field names would not be unique.
   */
  void renameField(CardType& cardType, const Uuid& fieldId, std::string name);
};

}
