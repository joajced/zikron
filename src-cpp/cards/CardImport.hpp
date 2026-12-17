#pragma once

#include <zikron/Uuid.hpp>

namespace zikron::cards {

struct CardImportRow {
  std::map<Uuid, std::string> fields;
  std::set<std::string> tags;
};

struct CardImport {
  std::int64_t deckId;
  std::int64_t templateId;
  std::string templateRevision;
  std::vector<CardImportRow> rows;
};

}
