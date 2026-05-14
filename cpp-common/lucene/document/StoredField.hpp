#pragma once

#include <memory>
#include <string>

#include "Field.hpp"
#include "../BytesRef.hpp"

namespace lucene::document {

class FieldType;

/**
 * A field whose value is stored so that it may be retrieved later.
 * Convenience subclass of Field with a frozen FieldType (stored=true, indexed=NONE).
 *
 * Mirrors Apache Lucene 9.7.0 StoredField.
 */
class StoredField : public Field {
 public:
  /** Static FieldType: stored only, not indexed */
  static std::shared_ptr<FieldType> TYPE();

  /**
   * Create a stored-only field with the given string value.
   *
   * @param name field name
   * @param value string value
   */
  StoredField(std::string name, std::string value);

  /**
   * Create a stored-only field with the given binary value.
   *
   * @param name field name
   * @param value binary value (not copied)
   */
  StoredField(std::string name, lucene::util::BytesRef value);

  /**
   * Create a stored-only field with the given long value.
   *
   * @param name field name
   * @param value long value
   */
  StoredField(std::string name, int64_t value);

  /**
   * Create a stored-only field with the given double value.
   *
   * @param name field name
   * @param value double value
   */
  StoredField(std::string name, double value);

  virtual ~StoredField() = default;
};

}  // namespace lucene::document
