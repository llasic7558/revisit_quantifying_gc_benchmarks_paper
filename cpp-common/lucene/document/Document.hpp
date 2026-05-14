#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "index/IndexableField.hpp"
#include "../BytesRef.hpp"

namespace lucene::document {

/**
 * Documents are the unit of indexing and search.
 *
 * A Document is a collection of IndexableField instances. Each field has a name
 * and value. Fields may be stored (and thus retrievable in search results) or
 * unstored (indexed only).
 *
 * Mirrors Apache Lucene 9.7.0 Document.
 */
class Document {
 private:
  std::vector<std::shared_ptr<lucene::index::IndexableField>> fields_;

 public:
  /** Constructs a new document with no fields. */
  Document() = default;

  virtual ~Document() = default;

  /**
   * Adds a field to the document.
   * Multiple fields with the same name are allowed; their indexed text
   * will be treated as concatenated for search purposes.
   *
   * @param field the field to add
   */
  void add(std::shared_ptr<lucene::index::IndexableField> field);

  /**
   * Removes the first field with the specified name.
   * If no field with the given name exists, the document remains unchanged.
   *
   * @param name the field name
   */
  void removeField(const std::string& name);

  /**
   * Removes all fields with the specified name.
   * If no field with the given name exists, the document remains unchanged.
   *
   * @param name the field name
   */
  void removeFields(const std::string& name);

  /**
   * Returns a vector of all fields with the given name.
   * Returns an empty vector if no matching fields exist.
   *
   * @param name the field name
   * @return vector of matching fields
   */
  std::vector<std::shared_ptr<lucene::index::IndexableField>> getFields(
      const std::string& name) const;

  /**
   * Returns all fields in the document.
   *
   * @return const reference to the internal fields vector
   */
  const std::vector<std::shared_ptr<lucene::index::IndexableField>>& getFields() const {
    return fields_;
  }

  /**
   * Returns the first field with the given name, or nullptr if none exist.
   *
   * @param name the field name
   * @return the field or nullptr
   */
  std::shared_ptr<lucene::index::IndexableField> getField(const std::string& name) const;

  /**
   * Returns the first string value of a field with the given name.
   * Returns std::nullopt if no field with that name exists or if the field
   * has no string value (e.g., binary-only fields).
   *
   * @param name the field name
   * @return the string value or std::nullopt
   */
  std::optional<std::string> get(const std::string& name) const;

  /**
   * Returns the first binary value of a field with the given name.
   * Returns std::nullopt if no field with that name exists or if the field
   * has no binary value.
   *
   * @param name the field name
   * @return the binary value or std::nullopt
   */
  std::optional<lucene::util::BytesRef> getBinaryValue(const std::string& name) const;

  /**
   * Returns all binary values of fields with the given name.
   * Returns an empty vector if no matching fields have binary values.
   *
   * @param name the field name
   * @return vector of binary values
   */
  std::vector<lucene::util::BytesRef> getBinaryValues(const std::string& name) const;

  /**
   * Returns a forward iterator to the first field.
   *
   * @return const_iterator
   */
  auto begin() const { return fields_.begin(); }

  /**
   * Returns a forward iterator to one past the last field.
   *
   * @return const_iterator
   */
  auto end() const { return fields_.end(); }

  /**
   * Removes all fields from the document.
   */
  void clear() { fields_.clear(); }

  /**
   * Returns the number of fields in the document.
   *
   * @return field count
   */
  std::size_t size() const { return fields_.size(); }
};

}  // namespace lucene::document
