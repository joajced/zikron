#pragma once

#include <zikron/decks/Deck.hpp>

import std;

struct sqlite3;

namespace zikron::storage {

class DeckRepository {
public:
  explicit DeckRepository(const std::filesystem::path& databasePath = "data/zikron.sqlite3"); // TODO: Evaluate hard-coded path
  ~DeckRepository();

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

  const std::string& getLastError() const noexcept;

private:
  // Temporary bootstrap responsibilities; move out when storage grows.
  void createDatabase(const std::filesystem::path& databasePath);
  void createDecksTable();

  sqlite3* database_{nullptr};
  std::string lastError_;
};

}
