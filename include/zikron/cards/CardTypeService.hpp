#pragma once

#include <zikron/cards/CardType.hpp>
#include <zikron/persistence/CardTypeRepository.hpp>

namespace zikron::cards {

class CardTypeService {
public:
  explicit CardTypeService(persistence::CardTypeRepository& repository) noexcept;
  CardType createCardType(std::string name, std::vector<std::string> fieldNames);
  std::vector<CardType> getAllCardTypes();
  CardType getCardTypeById(std::int64_t cardTypeId);
  CardType renameCardType(std::int64_t cardTypeId, std::string name);
  void deleteCardType(std::int64_t cardTypeId);
  CardType createField(std::int64_t cardTypeId, std::string name);
  void deleteField(std::int64_t cardTypeId, const Uuid& fieldId);
  /** @brief Reorder all definitions without changing their IDs or card contents. */
  CardType reorderFields(std::int64_t cardTypeId, const std::vector<Uuid>& fieldIds);
  /** @brief Select the field whose content supplies each card's sorting value. */
  CardType setSortField(std::int64_t cardTypeId, const Uuid& fieldId);
  CardType setFrontFields(std::int64_t cardTypeId, std::vector<Uuid> fieldIds);
  CardType renameField(std::int64_t cardTypeId, const Uuid& fieldId, std::string name);

  /**
   * @brief Rename a field while preserving its UUID and existing card values.
   * @throws std::out_of_range if the field is not part of this type.
   * @throws std::invalid_argument if field names would not be unique.
   */
  static void renameField(CardType& cardType, const Uuid& fieldId, std::string name);

private:
  persistence::CardTypeRepository& repository_;
};

}
