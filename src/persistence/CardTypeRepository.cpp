#include "CardSerialization.hpp"
#include "BrowseSearch.hpp"
#include <zikron/persistence/CardTypeRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

CardTypeRepository::CardTypeRepository(SqliteDatabase& database) noexcept
  : database_{database}
  , lastSaveError_{SaveError::None}
{}

bool CardTypeRepository::saveCardType(cards::CardType& cardType) {
  lastError_.clear();
  lastSaveError_ = SaveError::Database;
  try {
    const auto& definitions = cardType.getFieldDefinitions();
    const auto sortId = cardType.getSortFieldId();
    std::set<Uuid> ids;
    std::set<std::string> names;
    for (const auto& [id, name] : definitions) {
      if (name.find_first_not_of(" \t\n\r\f\v") == std::string::npos
          || !names.insert(name).second || !ids.insert(id).second) {
        throw std::invalid_argument{"Field IDs and names must be unique, and names must not be blank"};
      }
    }
    if ((definitions.empty() && sortId) || (!definitions.empty() && (!sortId || !ids.contains(*sortId)))) {
      throw std::invalid_argument{"Nonempty card types must select one of their fields for sorting"};
    }
    if (cardType.getName().find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
      throw std::invalid_argument{"Card type name must not be blank"};
    }
    Json::Value frontFields{Json::arrayValue};
    std::set<Uuid> frontIds;
    for (const auto& id : cardType.getFrontFieldIds()) {
      if (!ids.contains(id) || !frontIds.insert(id).second) {
        throw std::invalid_argument{"Invalid front field IDs"};
      }
      frontFields.append(id.toString());
    }
    auto transaction = database_.beginTransaction();
    const bool inserting = cardType.getId() == 0;
    std::optional<Uuid> previousSort;
    std::vector<Uuid> previousOrder;
    if (!inserting) {
      auto previous = database_.prepare("SELECT sort_field_id FROM card_types WHERE id=?1");
      previous.bindInt64(1, cardType.getId());
      if (!previous.step()) throw std::invalid_argument{"Card type does not exist"};
      if (!previous.isNull(0)) previousSort = Uuid::fromString(previous.columnText(0));
      previousOrder = browse_search::orderedFields(database_, cardType.getId());
    }
    const bool removed = std::ranges::any_of(previousOrder, [&](const auto& id) { return !ids.contains(id); });
    std::vector<std::pair<std::string, std::string>> sortValues;
    if (!inserting && (removed || previousSort != sortId)) {
      auto cards = database_.prepare("SELECT id, fields FROM cards WHERE card_type_id=?1");
      cards.bindInt64(1, cardType.getId());
      while (cards.step()) {
        const auto values = serialization::fieldsFromJson(serialization::parse(cards.columnText(1)));
        for (const auto& [id, html] : values) {
          if (!ids.contains(id)) {
            lastSaveError_ = SaveError::FieldInUse;
            lastError_ = "Cannot remove a field referenced by saved cards";
            return false;
          }
        }
        if (previousSort != sortId) {
          sortValues.emplace_back(cards.columnText(0), serialization::sortField(values, sortId));
        }
      }
    }

    auto type = database_.prepare(inserting
      ? "INSERT INTO card_types (name, sort_field_id, front_field_ids) VALUES (?1, ?2, ?3)"
      : "UPDATE card_types SET name=?1, sort_field_id=?2, front_field_ids=?3 WHERE id=?4");
    type.bindText(1, cardType.getName());
    if (sortId) type.bindText(2, sortId->toString());
    else type.bindNull(2);
    type.bindText(3, serialization::write(frontFields));
    if (!inserting) type.bindInt64(4, cardType.getId());
    type.execute();
    const auto typeId = inserting ? database_.lastInsertId() : cardType.getId();

    // Replacing definitions permits name and position swaps. The sort-field FK is deferred.
    auto remove = database_.prepare("DELETE FROM card_type_fields WHERE card_type_id=?1");
    remove.bindInt64(1, typeId);
    remove.execute();
    for (std::size_t position = 0; position < definitions.size(); ++position) {
      const auto& field = definitions[position];
      auto insert = database_.prepare(
        "INSERT INTO card_type_fields (id, card_type_id, name, position) VALUES (?1, ?2, ?3, ?4)");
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
    cards::CardType saved{typeId, cardType.getName(), definitions, sortId, cardType.getFrontFieldIds()};
    transaction.commit();
    cardType = std::move(saved);
    lastSaveError_ = SaveError::None;
    return true;
  } catch (const std::exception& error) {
    lastError_ = error.what();
    return false;
  }
}

std::optional<cards::CardType> CardTypeRepository::findCardTypeById(std::int64_t id) {
  auto transaction = database_.beginTransaction();
  auto type = database_.prepare("SELECT id, name, sort_field_id, front_field_ids FROM card_types WHERE id=?1");
  type.bindInt64(1, id);
  if (!type.step()) {
    transaction.commit();
    return std::nullopt;
  }
  const auto sortId = type.isNull(2) ? std::optional<Uuid>{} : Uuid::fromString(type.columnText(2));
  std::vector<cards::FieldDefinition> definitions;
  auto fields = database_.prepare(
    "SELECT id, name FROM card_type_fields WHERE card_type_id=?1 ORDER BY position");
  fields.bindInt64(1, id);
  while (fields.step()) definitions.push_back({Uuid::fromString(fields.columnText(0)), fields.columnText(1)});
  std::vector<Uuid> frontFields;
  const auto frontJson = serialization::parse(type.columnText(3));
  for (const auto& id : frontJson) frontFields.push_back(Uuid::fromString(id.asString()));
  cards::CardType result{type.columnInt64(0), type.columnText(1), std::move(definitions), sortId, std::move(frontFields)};
  transaction.commit();
  return result;
}

bool CardTypeRepository::deleteCardType(std::int64_t id) {
  auto transaction = database_.beginTransaction();
  auto cards = database_.prepare("SELECT 1 FROM cards WHERE card_type_id=?1 LIMIT 1");
  cards.bindInt64(1, id);
  if (cards.step()) throw std::invalid_argument{"Cannot delete a card type referenced by saved cards"};

  auto fields = database_.prepare("DELETE FROM card_type_fields WHERE card_type_id=?1");
  fields.bindInt64(1, id);
  fields.execute();

  auto type = database_.prepare("DELETE FROM card_types WHERE id=?1");
  type.bindInt64(1, id);
  type.execute();
  if (database_.changedRows() == 0) return false;

  transaction.commit();
  return true;
}

CardTypeRepository::SaveError CardTypeRepository::getLastSaveError() const noexcept {
  return lastSaveError_;
}

const std::string& CardTypeRepository::getLastError() const noexcept {
  return lastError_;
}


std::vector<cards::CardType> CardTypeRepository::findAllCardTypes() {
  std::vector<std::int64_t> ids;
  {
    auto statement = database_.prepare("SELECT id FROM card_types ORDER BY name, id");
    while (statement.step()) ids.push_back(statement.columnInt64(0));
  }
  std::vector<cards::CardType> result;
  for (const auto id : ids) result.push_back(*findCardTypeById(id));
  return result;
}
}