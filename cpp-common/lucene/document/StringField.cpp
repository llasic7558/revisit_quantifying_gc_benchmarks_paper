#include "StringField.hpp"

#include "FieldType.hpp"
#include "index/IndexOptions.hpp"
#include <memory>
#include <utility>

namespace lucene::document {

std::shared_ptr<FieldType> StringField::TYPE_NOT_STORED() {
  static std::shared_ptr<FieldType> type;
  static bool initialized = false;

  if (!initialized) {
    type = std::make_shared<FieldType>();
    type->setOmitNorms(true);
    type->setIndexOptions(lucene::index::IndexOptions::DOCS);
    type->setTokenized(false);
    type->setStored(false);
    type->freeze();
    initialized = true;
  }

  return type;
}

std::shared_ptr<FieldType> StringField::TYPE_STORED() {
  static std::shared_ptr<FieldType> type;
  static bool initialized = false;

  if (!initialized) {
    type = std::make_shared<FieldType>();
    type->setOmitNorms(true);
    type->setIndexOptions(lucene::index::IndexOptions::DOCS);
    type->setTokenized(false);
    type->setStored(true);
    type->freeze();
    initialized = true;
  }

  return type;
}

StringField::StringField(std::string name, std::string value, bool stored)
    : Field(std::move(name), std::move(value), stored ? TYPE_STORED() : TYPE_NOT_STORED()) {}

StringField::StringField(std::string name, lucene::util::BytesRef value, bool stored)
    : Field(std::move(name), value, stored ? TYPE_STORED() : TYPE_NOT_STORED()) {}

}  // namespace lucene::document
