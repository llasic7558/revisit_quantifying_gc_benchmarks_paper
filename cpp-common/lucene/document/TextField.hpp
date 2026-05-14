#pragma once

#include <memory>
#include <string>

#include "Field.hpp"

namespace lucene::document {

class FieldType;

/**
 * A field that is indexed and tokenized, without term vectors.
 * Used for full-text search on fields like 'body' or 'contents'.
 *
 * Convenience subclass of Field with frozen FieldType variants
 * (indexed, tokenized, optionally stored).
 *
 * Mirrors Apache Lucene 9.7.0 TextField.
 */
class TextField : public Field {
 public:
  /**
   * Static FieldType: indexed, tokenized, not stored.
   * IndexOptions = DOCS_AND_FREQS_AND_POSITIONS.
   */
  static std::shared_ptr<FieldType> TYPE_NOT_STORED();

  /**
   * Static FieldType: indexed, tokenized, stored.
   * IndexOptions = DOCS_AND_FREQS_AND_POSITIONS.
   */
  static std::shared_ptr<FieldType> TYPE_STORED();

  /**
   * Create a TextField with string value.
   *
   * @param name field name
   * @param value string value
   * @param stored true to store the value, false otherwise
   */
  TextField(std::string name, std::string value, bool stored);

  virtual ~TextField() = default;
};

}  // namespace lucene::document
