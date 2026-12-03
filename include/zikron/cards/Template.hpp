#pragma once

#include <zikron/Uuid.hpp>

import std;

namespace zikron::cards {

class TemplateConflict : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

struct FieldDefinition {
  Uuid id;
  std::string name;
  bool operator==(const FieldDefinition&) const = default;
};

class Template {
public:
  explicit Template(std::string name = {});
  Template(std::int64_t id, std::string name, std::vector<FieldDefinition> fieldDefinitions,
           std::optional<Uuid> sortFieldId, std::vector<Uuid> frontFieldIds = {},
           bool builtIn = false, std::string revision = {});

  std::int64_t getId() const noexcept;
  const std::string& getName() const noexcept;
  const std::vector<FieldDefinition>& getFieldDefinitions() const noexcept;
  std::optional<Uuid> getSortFieldId() const noexcept;

  const std::vector<Uuid>& getFrontFieldIds() const noexcept;
  void setFrontFieldIds(std::vector<Uuid> fieldIds);

  bool isBuiltIn() const noexcept;
  const std::string& getRevision() const noexcept;

  void setName(std::string name);
  void setFieldDefinitions(std::vector<FieldDefinition> fieldDefinitions);
  void setSortFieldId(std::optional<Uuid> fieldId);

private:
  std::int64_t id_; // Assigned by the database on first save.
  std::string name_;
  std::vector<FieldDefinition> fieldDefinitions_;
  std::optional<Uuid> sortFieldId_;
  std::vector<Uuid> frontFieldIds_;
  bool builtIn_;
  std::string revision_;
};

}