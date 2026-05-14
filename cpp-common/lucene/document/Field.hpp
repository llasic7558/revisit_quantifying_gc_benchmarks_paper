#pragma once

#include <memory>
#include <optional>
#include <string>

#include "../BytesRef.hpp"
#include "index/IndexableField.hpp"

// Forward declarations (Phase 5 Task 4)
namespace lucene::analysis {
class Analyzer;
class TokenStream;
}  // namespace lucene::analysis

namespace lucene::document {

class FieldType;

/**
 * Concrete, mutable implementation of IndexableField.
 * Stores a field name, type, and value (string, bytes, long, or double).
 * Supports Reader/TokenStream variants but not in Phase 5 Task 2 (throws).
 *
 * Mirrors Apache Lucene 9.7.0 Field.
 */
class Field : public lucene::index::IndexableField {
 protected:
  std::string name_;
  std::shared_ptr<FieldType> type_;

  // Value storage: exactly one should be set
  std::optional<std::string> stringValue_;
  std::optional<lucene::util::BytesRef> bytesValue_;
  std::optional<int64_t> longValue_;
  std::optional<double> doubleValue_;

 public:
  /**
   * Create field with string value.
   *
   * @param name field name
   * @param value string value
   * @param type field type
   */
  Field(std::string name, std::string value, std::shared_ptr<FieldType> type);

  /**
   * Create field with binary value (BytesRef).
   *
   * @param name field name
   * @param value binary value (not copied)
   * @param type field type
   */
  Field(std::string name, lucene::util::BytesRef value, std::shared_ptr<FieldType> type);

  /**
   * Create field with long value.
   *
   * @param name field name
   * @param value long value
   * @param type field type
   */
  Field(std::string name, int64_t value, std::shared_ptr<FieldType> type);

  /**
   * Create field with double value.
   *
   * @param name field name
   * @param value double value
   * @param type field type
   */
  Field(std::string name, double value, std::shared_ptr<FieldType> type);

  virtual ~Field() = default;

  // -----------------------------------------------------------------------
  // IndexableField overrides
  // -----------------------------------------------------------------------

  const std::string& name() const override { return name_; }

  const lucene::index::IndexableFieldType& fieldType() const override;

  std::shared_ptr<lucene::analysis::TokenStream> tokenStream(
      lucene::analysis::Analyzer& analyzer,
      std::shared_ptr<lucene::analysis::TokenStream> reuse) override;

  lucene::util::BytesRef binaryValue() const override;

  const std::string* stringValue() const override;

  std::optional<int64_t> numericValueLong() const override { return longValue_; }

  std::optional<double> numericValueDouble() const override { return doubleValue_; }
};

}  // namespace lucene::document
