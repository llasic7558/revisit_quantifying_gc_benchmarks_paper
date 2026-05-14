#include "StoredField.hpp"

#include "FieldType.hpp"
#include "index/IndexOptions.hpp"
#include <memory>
#include <utility>

namespace lucene::document {

std::shared_ptr<FieldType> StoredField::TYPE() {
  static std::shared_ptr<FieldType> type;
  static bool initialized = false;

  if (!initialized) {
    type = std::make_shared<FieldType>();
    type->setStored(true);
    type->setTokenized(false);
    type->setIndexOptions(lucene::index::IndexOptions::NONE);
    type->freeze();
    initialized = true;
  }

  return type;
}

StoredField::StoredField(std::string name, std::string value)
    : Field(std::move(name), std::move(value), TYPE()) {}

StoredField::StoredField(std::string name, lucene::util::BytesRef value)
    : Field(std::move(name), value, TYPE()) {}

StoredField::StoredField(std::string name, int64_t value)
    : Field(std::move(name), value, TYPE()) {}

StoredField::StoredField(std::string name, double value)
    : Field(std::move(name), value, TYPE()) {}

}  // namespace lucene::document
