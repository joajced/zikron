#pragma once

#include <zikron/cards/CardType.hpp>

namespace zikron::persistence {

class SqliteDatabase;

class CardTypeRepository {
public:
  enum class SaveError { None, FieldInUse, Database };

  // The database must outlive this repository.
  explicit CardTypeRepository(SqliteDatabase& database) noexcept;

  CardTypeRepository(const CardTypeRepository&) = delete;
  CardTypeRepository& operator=(const CardTypeRepository&) = delete;

  bool saveCardType(cards::CardType& cardType);
  std::optional<cards::CardType> findCardTypeById(std::int64_t id);
  std::vector<cards::CardType> findAllCardTypes();
  bool deleteCardType(std::int64_t id);
  const std::string& getLastError() const noexcept;
  SaveError getLastSaveError() const noexcept;

private:
  SqliteDatabase& database_;
  std::string lastError_;
  SaveError lastSaveError_;
};

}
