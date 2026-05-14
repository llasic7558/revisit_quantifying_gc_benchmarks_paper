#include "Field.hpp"

#include "FieldType.hpp"
#include "../BytesRef.hpp"
#include "../analysis/TokenStream.hpp"
#include "../analysis/tokenattributes/CharTermAttribute.hpp"
#include "../analysis/tokenattributes/OffsetAttribute.hpp"
#include "../analysis/tokenattributes/PositionIncrementAttribute.hpp"

#include <stdexcept>
#include <memory>
#include <utility>

namespace lucene::document {

// =============================================================================
// StringTokenStream — produces a single-token stream from a string literal.
// Used by Field::tokenStream() for non-tokenized (StringField) fields.
// =============================================================================

class StringTokenStream : public lucene::analysis::TokenStream {
 public:
  explicit StringTokenStream(std::string value)
      : value_(std::move(value)),
        emitted_(false),
        termAttr_(addAttribute<lucene::analysis::tokenattributes::CharTermAttribute>()),
        offsetAttr_(addAttribute<lucene::analysis::tokenattributes::OffsetAttribute>()),
        posIncrAttr_(addAttribute<lucene::analysis::tokenattributes::PositionIncrementAttribute>()) {}

  void reset() override {
    lucene::analysis::TokenStream::reset();
    emitted_ = false;
  }

  bool incrementToken() override {
    if (emitted_) return false;
    clearAttributes();
    emitted_ = true;
    // Set the single token: term = entire value, offsets = [0, value_.size())
    termAttr_->copyBuffer(value_.data(), 0, static_cast<int32_t>(value_.size()));
    offsetAttr_->setOffset(0, static_cast<int32_t>(value_.size()));
    posIncrAttr_->setPositionIncrement(1);
    return true;
  }

  void close() override {}

 private:
  std::string value_;
  bool emitted_;
  std::shared_ptr<lucene::analysis::tokenattributes::CharTermAttribute> termAttr_;
  std::shared_ptr<lucene::analysis::tokenattributes::OffsetAttribute> offsetAttr_;
  std::shared_ptr<lucene::analysis::tokenattributes::PositionIncrementAttribute> posIncrAttr_;
};

// =============================================================================
// Field
// =============================================================================

Field::Field(std::string name, std::string value, std::shared_ptr<FieldType> type)
    : name_(std::move(name)), type_(type), stringValue_(std::move(value)) {
  if (type_ == nullptr) {
    throw std::runtime_error("Field type must not be null");
  }
}

Field::Field(std::string name, lucene::util::BytesRef value, std::shared_ptr<FieldType> type)
    : name_(std::move(name)), type_(type), bytesValue_(value) {
  if (type_ == nullptr) {
    throw std::runtime_error("Field type must not be null");
  }
}

Field::Field(std::string name, int64_t value, std::shared_ptr<FieldType> type)
    : name_(std::move(name)), type_(type), longValue_(value) {
  if (type_ == nullptr) {
    throw std::runtime_error("Field type must not be null");
  }
}

Field::Field(std::string name, double value, std::shared_ptr<FieldType> type)
    : name_(std::move(name)), type_(type), doubleValue_(value) {
  if (type_ == nullptr) {
    throw std::runtime_error("Field type must not be null");
  }
}

const lucene::index::IndexableFieldType& Field::fieldType() const {
  return *type_;
}

std::shared_ptr<lucene::analysis::TokenStream> Field::tokenStream(
    lucene::analysis::Analyzer& /*analyzer*/,
    std::shared_ptr<lucene::analysis::TokenStream> /*reuse*/) {
  // Non-tokenized indexed fields (e.g. StringField): produce a single-term
  // stream from the field's string value.  BytesRef-backed fields (StringField)
  // expose their value via binaryValue(); string-backed fields via stringValue().
  if (stringValue_.has_value()) {
    return std::make_shared<StringTokenStream>(stringValue_.value());
  }
  if (bytesValue_.has_value()) {
    return std::make_shared<StringTokenStream>(bytesValue_.value().utf8ToString());
  }
  // Long/double values: not indexed as terms in Phase 5.
  return nullptr;
}

lucene::util::BytesRef Field::binaryValue() const {
  if (bytesValue_.has_value()) {
    return bytesValue_.value();
  }
  return lucene::util::BytesRef();
}

const std::string* Field::stringValue() const {
  if (stringValue_.has_value()) {
    return &stringValue_.value();
  }
  return nullptr;
}

}  // namespace lucene::document
