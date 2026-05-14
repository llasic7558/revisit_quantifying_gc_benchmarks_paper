#include "Document.hpp"

#include <algorithm>
#include <memory>
#include <optional>

namespace lucene::document {

void Document::add(std::shared_ptr<lucene::index::IndexableField> field) {
  fields_.push_back(field);
}

void Document::removeField(const std::string& name) {
  auto it = std::find_if(fields_.begin(), fields_.end(),
                         [&name](const auto& field) { return field->name() == name; });
  if (it != fields_.end()) {
    fields_.erase(it);
  }
}

void Document::removeFields(const std::string& name) {
  fields_.erase(
      std::remove_if(fields_.begin(), fields_.end(),
                     [&name](const auto& field) { return field->name() == name; }),
      fields_.end());
}

std::vector<std::shared_ptr<lucene::index::IndexableField>> Document::getFields(
    const std::string& name) const {
  std::vector<std::shared_ptr<lucene::index::IndexableField>> result;
  for (const auto& field : fields_) {
    if (field->name() == name) {
      result.push_back(field);
    }
  }
  return result;
}

std::shared_ptr<lucene::index::IndexableField> Document::getField(
    const std::string& name) const {
  for (const auto& field : fields_) {
    if (field->name() == name) {
      return field;
    }
  }
  return nullptr;
}

std::optional<std::string> Document::get(const std::string& name) const {
  for (const auto& field : fields_) {
    if (field->name() == name) {
      const std::string* str_val = field->stringValue();
      if (str_val != nullptr) {
        return *str_val;
      }
    }
  }
  return std::nullopt;
}

std::optional<lucene::util::BytesRef> Document::getBinaryValue(
    const std::string& name) const {
  for (const auto& field : fields_) {
    if (field->name() == name) {
      lucene::util::BytesRef bytes_val = field->binaryValue();
      if (bytes_val.length > 0) {
        return bytes_val;
      }
    }
  }
  return std::nullopt;
}

std::vector<lucene::util::BytesRef> Document::getBinaryValues(
    const std::string& name) const {
  std::vector<lucene::util::BytesRef> result;
  for (const auto& field : fields_) {
    if (field->name() == name) {
      lucene::util::BytesRef bytes_val = field->binaryValue();
      if (bytes_val.length > 0) {
        result.push_back(bytes_val);
      }
    }
  }
  return result;
}

}  // namespace lucene::document
