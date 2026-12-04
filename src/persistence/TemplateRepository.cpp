#include "CardSerialization.hpp"
#include "BrowseSearch.hpp"
#include <zikron/persistence/TemplateRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

TemplateRepository::TemplateRepository(SqliteDatabase& database) noexcept
  : database_{database}
  , lastSaveError_{SaveError::None}
{}

bool TemplateRepository::saveTemplate(cards::Template& definition, const FieldCounts* expectedFieldLoss) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  try {
    const auto& definitions = definition.getFieldDefinitions();
    const auto sortId = definition.getSortFieldId();
    std::set<Uuid> ids;
    std::set<std::string> names;
    for (const auto& [id, name] : definitions) {
      if (name.find_first_not_of(" \t\n\r\f\v") == std::string::npos
          || !names.insert(name).second || !ids.insert(id).second) {
        throw std::invalid_argument{"Field IDs and names must be unique, and names must not be blank"};
      }
    }
    if ((definitions.empty() && sortId) || (!definitions.empty() && (!sortId || !ids.contains(*sortId)))) {
      throw std::invalid_argument{"Nonempty templates must select one of their fields for sorting"};
    }
    if (definition.getName().find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
      throw std::invalid_argument{"Template name must not be blank"};
    }
    Json::Value frontFields{Json::arrayValue};
    std::set<Uuid> frontIds;
    for (const auto& id : definition.getFrontFieldIds()) {
      if (!ids.contains(id) || !frontIds.insert(id).second) {
        throw std::invalid_argument{"Invalid front field IDs"};
      }
      frontFields.append(id.toString());
    }
    auto transaction = database_.beginTransaction();
    const bool inserting = definition.getId() == 0;
    std::optional<Uuid> previousSort;
    std::vector<Uuid> previousOrder;
    if (!inserting) {
      auto previous = database_.prepare(R"sql(
        SELECT t.sort_field_id, m.built_in_key IS NOT NULL, COALESCE(m.revision, '')
        FROM templates t LEFT JOIN template_metadata m ON m.template_id=t.id WHERE t.id=?1
      )sql");
      previous.bindInt64(1, definition.getId());
      if (!previous.step()) throw std::invalid_argument{"Template does not exist"};
      if (previous.columnInt64(1)) {
        lastSaveError_ = SaveError::Protected;
        lastError_ = "Built-in templates are read-only";
        return false;
      }
      if (previous.columnText(2) != definition.getRevision()) {
        lastSaveError_ = SaveError::Conflict;
        lastError_ = "This template changed. Reload it before saving.";
        return false;
      }
      if (!previous.isNull(0)) previousSort = Uuid::fromString(previous.columnText(0));
      previousOrder = browse_search::orderedFields(database_, definition.getId());
    }
    std::vector<Uuid> removed;
    for (const auto& id : previousOrder) {
      if (!ids.contains(id)) removed.push_back(id);
    }
    if (expectedFieldLoss && countFieldContent(definition.getId(), removed) != *expectedFieldLoss) {
      lastSaveError_ = SaveError::Conflict;
      lastError_ = "The field removal impact changed. Review the new counts before saving.";
      return false;
    }
    for (const auto& id : removed) {
      const auto path = "$." + id.toString();
      if (!expectedFieldLoss) {
        auto check = database_.prepare("SELECT 1 FROM cards WHERE template_id=?1 AND json_type(fields, ?2) IS NOT NULL LIMIT 1");
        check.bindInt64(1, definition.getId());
        check.bindText(2, path);
        if (!check.step()) continue;
        lastSaveError_ = SaveError::FieldInUse;
        lastError_ = "Cannot remove a field referenced by saved cards";
        return false;
      }
      auto clear = database_.prepare(R"sql(
        UPDATE cards SET fields=json_remove(fields, ?2)
        WHERE template_id=?1 AND json_type(fields, ?2) IS NOT NULL
      )sql");
      clear.bindInt64(1, definition.getId());
      clear.bindText(2, path);
      clear.execute();
    }
    std::vector<std::pair<std::string, std::string>> sortValues;
    if (!inserting && previousSort != sortId) {
      auto cards = database_.prepare("SELECT id, fields FROM cards WHERE template_id=?1");
      cards.bindInt64(1, definition.getId());
      while (cards.step()) {
        const auto values = serialization::fieldsFromJson(serialization::parse(cards.columnText(1)));
        sortValues.emplace_back(cards.columnText(0), serialization::sortField(values, sortId));
      }
    }

    auto type = database_.prepare(inserting
      ? "INSERT INTO templates (name, sort_field_id, front_field_ids) VALUES (?1, ?2, ?3)"
      : "UPDATE templates SET name=?1, sort_field_id=?2, front_field_ids=?3 WHERE id=?4");
    type.bindText(1, definition.getName());
    if (sortId) type.bindText(2, sortId->toString());
    else type.bindNull(2);
    type.bindText(3, serialization::write(frontFields));
    if (!inserting) type.bindInt64(4, definition.getId());
    type.execute();
    const auto typeId = inserting ? database_.lastInsertId() : definition.getId();

    // Replacing definitions permits name and position swaps. The sort-field FK is deferred.
    auto remove = database_.prepare("DELETE FROM template_fields WHERE template_id=?1");
    remove.bindInt64(1, typeId);
    remove.execute();
    for (std::size_t position = 0; position < definitions.size(); ++position) {
      const auto& field = definitions[position];
      auto insert = database_.prepare(
        "INSERT INTO template_fields (id, template_id, name, position) VALUES (?1, ?2, ?3, ?4)");
      insert.bindText(1, field.id.toString());
      insert.bindInt64(2, typeId);
      insert.bindText(3, field.name);
      insert.bindInt64(4, static_cast<std::int64_t>(position));
      insert.execute();
    }
    for (const auto& [id, value] : sortValues) {
      auto update = database_.prepare("UPDATE cards SET sort_field=?1 WHERE id=?2");
      update.bindText(1, value);
      update.bindText(2, id);
      update.execute();
    }
    const auto definitionIds = definitions | std::views::transform([](const auto& field) { return field.id; });
    if (!inserting && (previousSort != sortId || !std::ranges::equal(previousOrder, definitionIds))) {
      browse_search::refresh(database_, typeId);
    }
    const auto revision = Uuid::generateV4().toString();
    auto metadata = database_.prepare(R"sql(
      INSERT INTO template_metadata (template_id, revision) VALUES (?1, ?2)
      ON CONFLICT(template_id) DO UPDATE SET revision=excluded.revision
    )sql");
    metadata.bindInt64(1, typeId);
    metadata.bindText(2, revision);
    metadata.execute();
    cards::Template saved{typeId, definition.getName(), definitions, sortId, definition.getFrontFieldIds(), false, revision};
    transaction.commit();
    definition = std::move(saved);
    lastSaveError_ = SaveError::None;
    return true;
  } catch (const std::invalid_argument& error) {
    lastSaveError_ = SaveError::Invalid;
    lastError_ = error.what();
    return false;
  } catch (const std::exception& error) {
    lastError_ = error.what();
    return false;
  }
}

std::optional<cards::Template> TemplateRepository::findTemplateById(std::int64_t id) {
  auto transaction = database_.beginTransaction();
  auto result = findTemplateById(id, transaction);
  transaction.commit();
  return result;
}

std::optional<cards::Template> TemplateRepository::findTemplateById(std::int64_t id,
                                                                   const SqliteTransaction& transaction) {
  transaction.requireActiveFor(database_);
  auto type = database_.prepare(R"sql(
    SELECT t.id, t.name, t.sort_field_id, t.front_field_ids, m.built_in_key IS NOT NULL, COALESCE(m.revision, '')
    FROM templates t LEFT JOIN template_metadata m ON m.template_id=t.id WHERE t.id=?1
  )sql");
  type.bindInt64(1, id);
  if (!type.step()) return std::nullopt;
  const auto sortId = type.isNull(2) ? std::optional<Uuid>{} : Uuid::fromString(type.columnText(2));
  std::vector<cards::FieldDefinition> definitions;
  auto fields = database_.prepare(
    "SELECT id, name FROM template_fields WHERE template_id=?1 ORDER BY position");
  fields.bindInt64(1, id);
  while (fields.step()) definitions.push_back({Uuid::fromString(fields.columnText(0)), fields.columnText(1)});
  std::vector<Uuid> frontFields;
  const auto frontJson = serialization::parse(type.columnText(3));
  for (const auto& id : frontJson) frontFields.push_back(Uuid::fromString(id.asString()));
  return cards::Template{type.columnInt64(0), type.columnText(1), std::move(definitions), sortId,
                         std::move(frontFields), type.columnInt64(4) != 0, type.columnText(5)};
}

TemplateRepository::FieldCounts TemplateRepository::countFieldContent(std::int64_t id, const std::vector<Uuid>& fields) {
  FieldCounts counts;
  for (const auto& field : fields) counts.emplace(field, 0);
  if (counts.empty()) return counts;
  auto statement = database_.prepare(R"sql(
    SELECT entry.key, COUNT(*) FROM cards, json_each(cards.fields) AS entry
    WHERE cards.template_id=?1 AND entry.value <> '' GROUP BY entry.key
  )sql");
  statement.bindInt64(1, id);
  while (statement.step()) {
    if (const auto match = counts.find(Uuid::fromString(statement.columnText(0))); match != counts.end()) {
      match->second = statement.columnInt64(1);
    }
  }
  return counts;
}

std::map<std::int64_t, std::int64_t> TemplateRepository::countCardsByTemplate() {
  std::map<std::int64_t, std::int64_t> counts;
  auto statement = database_.prepare("SELECT template_id, COUNT(*) FROM cards GROUP BY template_id");
  while (statement.step()) counts.emplace(statement.columnInt64(0), statement.columnInt64(1));
  return counts;
}

bool TemplateRepository::deleteTemplate(std::int64_t id, std::optional<std::int64_t> expectedCardCount,
                                        std::string_view revision) {
  auto transaction = database_.beginTransaction();
  auto typeInfo = database_.prepare(R"sql(
    SELECT m.built_in_key IS NOT NULL, COALESCE(m.revision, ''),
      (SELECT COUNT(*) FROM cards WHERE template_id=t.id)
    FROM templates t LEFT JOIN template_metadata m ON m.template_id=t.id WHERE t.id=?1
  )sql");
  typeInfo.bindInt64(1, id);
  if (!typeInfo.step()) return false;
  if (typeInfo.columnInt64(0)) throw std::invalid_argument{"Built-in templates cannot be deleted"};
  const auto count = typeInfo.columnInt64(2);
  if (expectedCardCount && (*expectedCardCount != count || typeInfo.columnText(1) != revision)) {
    throw cards::TemplateConflict{"This template or its card count changed. Review it before deleting."};
  }
  if (!expectedCardCount && count) throw std::invalid_argument{"Confirm the card count before deleting this type"};
  auto cards = database_.prepare("DELETE FROM cards WHERE template_id=?1");
  cards.bindInt64(1, id);
  cards.execute();

  auto fields = database_.prepare("DELETE FROM template_fields WHERE template_id=?1");
  fields.bindInt64(1, id);
  fields.execute();

  auto type = database_.prepare("DELETE FROM templates WHERE id=?1");
  type.bindInt64(1, id);
  type.execute();
  if (database_.changedRows() == 0) return false;

  transaction.commit();
  return true;
}

TemplateRepository::SaveError TemplateRepository::getLastSaveError() const noexcept {
  return lastSaveError_;
}

const std::string& TemplateRepository::getLastError() const noexcept {
  return lastError_;
}


std::vector<cards::Template> TemplateRepository::findAllTemplates() {
  std::vector<std::int64_t> ids;
  {
    auto statement = database_.prepare("SELECT id FROM templates ORDER BY name, id");
    while (statement.step()) ids.push_back(statement.columnInt64(0));
  }
  std::vector<cards::Template> result;
  for (const auto id : ids) result.push_back(*findTemplateById(id));
  return result;
}
}