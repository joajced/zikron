#pragma once

#include <zikron/Uuid.hpp>

import std;

namespace zikron::cards {

struct FieldDefinition {
  Uuid id;
  std::string name;
  bool operator==(const FieldDefinition&) const = default;
};

class CardType {
public:
  explicit CardType(std::string name = {});
  CardType(std::int64_t id, std::string name, std::vector<FieldDefinition> fieldDefinitions,
           std::optional<Uuid> sortFieldId, std::vector<Uuid> frontFieldIds = {});

  std::int64_t getId() const noexcept;
  const std::string& getName() const noexcept;
  const std::vector<FieldDefinition>& getFieldDefinitions() const noexcept;
  std::optional<Uuid> getSortFieldId() const noexcept;

  const std::vector<Uuid>& getFrontFieldIds() const noexcept;
  void setFrontFieldIds(std::vector<Uuid> fieldIds);

  void setName(std::string name);
  void setFieldDefinitions(std::vector<FieldDefinition> fieldDefinitions);
  void setSortFieldId(std::optional<Uuid> fieldId);

private:
  std::int64_t id_; // Assigned by the database on first save.
  std::string name_;
  std::vector<FieldDefinition> fieldDefinitions_;
  std::optional<Uuid> sortFieldId_;
  std::vector<Uuid> frontFieldIds_;
};

}