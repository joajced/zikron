#include <zikron/persistence/CardTypeRepository.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace zikron::persistence {

CardTypeRepository::CardTypeRepository(SqliteDatabase& database) noexcept
  : database_{database}
{}

bool CardTypeRepository::saveCardType(cards::CardType& cardType) {
  lastError_.clear();
  try {
    std::set<std::string> names;
    for (const auto& [id, name] : cardType.getFieldDefinitions()) {
      if (!names.insert(name).second) {
        lastError_ = "Field names must be unique within a card type";
        return false;
      }
    }
    auto transaction = database_.beginTransaction();
    const bool inserting = cardType.getId() == 0;
    auto type = database_.prepare(inserting
      ? "INSERT INTO card_types (name) VALUES (?1)"
      : "UPDATE card_types SET name=?1 WHERE id=?2");
    type.bindText(1, cardType.getName());
    if (!inserting) type.bindInt64(2, cardType.getId());
    type.execute();
    if (!inserting && database_.changedRows() == 0) {
      lastError_ = "Card type does not exist in this database";
      return false;
    }
    const auto typeId = inserting ? database_.lastInsertId() : cardType.getId();
    std::map<Uuid, std::string> existing;
    {
      auto fields = database_.prepare(
        "SELECT id, name FROM card_type_fields WHERE card_type_id=?1");
      fields.bindInt64(1, typeId);
      while (fields.step()) {
        existing.emplace(Uuid::fromString(fields.columnText(0)), fields.columnText(1));
      }
    }

    for (const auto& [id, name] : existing) {
      if (!cardType.getFieldDefinitions().contains(id)) {
        // Referenced definitions cannot be removed; SQLite rolls the entire save back.
        auto remove = database_.prepare("DELETE FROM card_type_fields WHERE id=?1");
        remove.bindText(1, id.toString());
        remove.execute();
      } else if (cardType.getFieldDefinitions().at(id) != name) {
        // Temporarily free names so two existing fields can exchange their names.
        auto temporary = Uuid::generateV4().toString();
        while (true) {
          auto used = database_.prepare(
            "SELECT 1 FROM card_type_fields WHERE card_type_id=?1 AND name=?2");
          used.bindInt64(1, typeId);
          used.bindText(2, temporary);
          if (!names.contains(temporary) && !used.step()) break;
          temporary += '_';
        }
        auto rename = database_.prepare("UPDATE card_type_fields SET name=?1 WHERE id=?2");
        rename.bindText(1, temporary);
        rename.bindText(2, id.toString());
        rename.execute();
      }
    }
    for (const auto& [id, name] : cardType.getFieldDefinitions()) {
      auto field = database_.prepare(existing.contains(id)
        ? "UPDATE card_type_fields SET name=?1 WHERE id=?2 AND card_type_id=?3"
        : "INSERT INTO card_type_fields (name, id, card_type_id) VALUES (?1, ?2, ?3)");
      field.bindText(1, name);
      field.bindText(2, id.toString());
      field.bindInt64(3, typeId);
      field.execute();
    }
    cards::CardType saved{typeId, cardType.getName(), cardType.getFieldDefinitions()};
    transaction.commit();
    cardType = std::move(saved);
    return true;
  } catch (const SqliteError& error) {
    lastError_ = error.what();
    return false;
  }
}

std::optional<cards::CardType> CardTypeRepository::findCardTypeById(std::int64_t id) {
  auto transaction = database_.beginTransaction();
  auto type = database_.prepare("SELECT id, name FROM card_types WHERE id=?1");
  type.bindInt64(1, id);
  if (!type.step()) {
    transaction.commit();
    return std::nullopt;
  }
  std::map<Uuid, std::string> definitions;
  auto fields = database_.prepare(
    "SELECT id, name FROM card_type_fields WHERE card_type_id=?1");
  fields.bindInt64(1, id);
  while (fields.step()) {
    definitions.emplace(Uuid::fromString(fields.columnText(0)), fields.columnText(1));
  }
  cards::CardType result{type.columnInt64(0), type.columnText(1), std::move(definitions)};
  transaction.commit();
  return result;
}

const std::string& CardTypeRepository::getLastError() const noexcept {
  return lastError_;
}

}
