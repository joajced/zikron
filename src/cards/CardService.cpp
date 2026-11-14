#include <zikron/cards/CardService.hpp>

namespace zikron::cards {

void CardService::createCard(std::int64_t deckId) {
  Card card{deckId};
  if (!repository_.saveCard(card)) {
    throw std::runtime_error{repository_.getLastError()};
  }
};

}
