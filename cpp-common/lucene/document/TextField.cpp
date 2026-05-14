#include "TextField.hpp"

#include "FieldType.hpp"
#include "index/IndexOptions.hpp"
#include <memory>
#include <utility>

namespace lucene::document {

std::shared_ptr<FieldType> TextField::TYPE_NOT_STORED() {
  static std::shared_ptr<FieldType> type;
  static bool initialized = false;

  if (!initialized) {
    type = std::make_shared<FieldType>();
    type->setIndexOptions(lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);
    type->setTokenized(true);
    type->setStored(false);
    type->freeze();
    initialized = true;
  }

  return type;
}

std::shared_ptr<FieldType> TextField::TYPE_STORED() {
  static std::shared_ptr<FieldType> type;
  static bool initialized = false;

  if (!initialized) {
    type = std::make_shared<FieldType>();
    type->setIndexOptions(lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);
    type->setTokenized(true);
    type->setStored(true);
    type->freeze();
    initialized = true;
  }

  return type;
}

TextField::TextField(std::string name, std::string value, bool stored)
    : Field(std::move(name), std::move(value), stored ? TYPE_STORED() : TYPE_NOT_STORED()) {}

}  // namespace lucene::document
