#include <zikron/Deck.hpp>

using Clock = std::chrono::system_clock;

zikron::Deck::Deck()
  : id_{0} // TODO: Decide logic. Auto-increment?
  , dateCreated_{std::chrono::floor<std::chrono::seconds>(Clock::now())}
  , dateModified_{dateCreated_}
{}
