#pragma once

#include <zikron/Uuid.hpp>

import std;

namespace zikron::storage {
class CardTypeRepository;
}

namespace zikron::cards {

class CardType {
public:
  explicit CardType(std::string name = {});

  std::int64_t getId() const noexcept;
  const std::string& getName() const noexcept;
  const std::map<Uuid, std::string>& getFieldDefinitions() const noexcept;

  void setName(std::string name);
  // Field definitions use globally unique IDs. Validation belongs to the service.
  void setFieldDefinitions(std::map<Uuid, std::string> fieldDefinitions);

private:
  friend class zikron::storage::CardTypeRepository;

  std::int64_t id_; // Assigned by the database on first save.
  std::string name_;
  std::map<Uuid, std::string> fieldDefinitions_;
};

}
