#pragma once

namespace zikron::storage::detail {

// Shared temporary bootstrap schema for both repositories.
inline constexpr auto deckSchema = R"sql(
    CREATE TABLE IF NOT EXISTS decks (
      id INTEGER PRIMARY KEY,
      name TEXT NOT NULL,
      date_created INTEGER NOT NULL,
      date_modified INTEGER NOT NULL
    );
    INSERT INTO decks (id, name, date_created, date_modified)
    VALUES (1, 'Default', CAST(strftime('%s', 'now') AS INTEGER),
                         CAST(strftime('%s', 'now') AS INTEGER))
    ON CONFLICT(id) DO NOTHING;
  )sql";

}
