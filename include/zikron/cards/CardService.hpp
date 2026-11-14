#pragma once

#include <zikron/storage/CardRepository.hpp>

namespace zikron::cards {

class CardService {
public:
  void createCard();

private:
  zikron::storage::CardRepository repository_;
};

}
