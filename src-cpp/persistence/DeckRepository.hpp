#pragma once

#include <zikron/decks/Deck.hpp>
#include <zikron/decks/DeckOptionsGroup.hpp>

import std;

namespace zikron::persistence {

class SqliteDatabase;

class DeckRepository {
public:
  // The database must outlive this repository.
  explicit DeckRepository(SqliteDatabase& database) noexcept;

  DeckRepository(const DeckRepository&) = delete;
  DeckRepository& operator=(const DeckRepository&) = delete;

  /**
   * @brief Insert a new deck and assign its ID, or update an existing deck.
   * @return true on success; false with details in getLastError() on failure.
   */
  bool saveDeck(zikron::decks::Deck& deck); // TODO: Evaluate use of std::optional

  /**
   * @brief Load an existing deck by ID.
   * @return The stored deck, or std::nullopt if no deck matches.
   * @throws std::runtime_error if the lookup fails.
   */
  std::optional<zikron::decks::Deck> findDeckById(std::int64_t id);

  std::vector<decks::Deck> findAllDecks(bool includeEmptyDefault = true);

  bool deleteDeck(std::int64_t id);
  std::optional<decks::DeckOptionsGroup> findDeckOptions(std::int64_t deckId);
  std::map<std::int64_t, decks::DeckOptionsGroup> findAllDeckOptions();
  bool saveDeckOptions(const decks::DeckOptionsGroup& options);

  const std::string& getLastError() const noexcept;

private:
  SqliteDatabase& database_;
  std::string lastError_;
};

}
