#pragma once

#include <memory>
#include <string>

#include "Field.hpp"
#include "../BytesRef.hpp"

namespace lucene::document {

class FieldType;

/**
 * A field that is indexed but not tokenized: the entire String value
 * is indexed as a single token. Used for fields like 'country' or 'id'.
 *
 * Convenience subclass of Field with frozen FieldType variants
 * (indexed but not tokenized, DOCS only, optionally stored).
 *
 * Mirrors Apache Lucene 9.7.0 StringField.
 */
class StringField : public Field {
 public:
  /**
   * Static FieldType: indexed but not tokenized, DOCS only, not stored.
   */
  static std::shared_ptr<FieldType> TYPE_NOT_STORED();

  /**
   * Static FieldType: indexed but not tokenized, DOCS only, stored.
   */
  static std::shared_ptr<FieldType> TYPE_STORED();

  /**
   * Create a StringField with string value.
   *
   * @param name field name
   * @param value string value
   * @param stored true to store the value, false otherwise
   */
  StringField(std::string name, std::string value, bool stored);

  /**
   * Create a StringField with binary value.
   *
   * @param name field name
   * @param value binary value (not copied)
   * @param stored true to store the value, false otherwise
   */
  StringField(std::string name, lucene::util::BytesRef value, bool stored);

  virtual ~StringField() = default;
};

}  // namespace lucene::document
