#pragma once

#include <zikron/decks/Deck.hpp>

struct sqlite3;

namespace zikron::storage {

class DeckRepository {
public:
  explicit DeckRepository(const std::filesystem::path& databasePath = "data/zikron.sqlite3");
  ~DeckRepository();

  DeckRepository(const DeckRepository&) = delete;
  DeckRepository& operator=(const DeckRepository&) = delete;

  /**
   * @brief Insert a new deck and assign its ID, or update an existing deck.
   * @return true on success; false with details in getLastError() on failure.
   */
  bool saveDeck(zikron::decks::Deck& deck);
  const std::string& getLastError() const noexcept;

private:
  // Temporary bootstrap responsibilities; move out when storage grows.
  void createDatabase(const std::filesystem::path& databasePath);
  void createDecksTable();

  sqlite3* database_{nullptr};
  std::string lastError_;
};

}
