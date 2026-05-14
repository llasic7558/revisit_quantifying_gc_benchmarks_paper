#pragma once

#include <cstdint>
#include <string>

#include "index/DocValuesType.hpp"
#include "index/IndexableField.hpp"
#include "index/IndexOptions.hpp"

namespace lucene::document {

/**
 * Concrete, mutable implementation of IndexableFieldType.
 * Describes the properties of a field, with setters for all properties.
 * Can be frozen to prevent further modifications.
 *
 * Mirrors Apache Lucene 9.7.0 FieldType.
 */
class FieldType : public lucene::index::IndexableFieldType {
 public:
  /**
   * Create a new FieldType with default properties:
   * - stored = false
   * - tokenized = true
   * - storeTermVectors = false
   * - storeTermVectorOffsets = false
   * - storeTermVectorPositions = false
   * - storeTermVectorPayloads = false
   * - omitNorms = false
   * - indexOptions = DOCS_AND_FREQS_AND_POSITIONS
   * - docValuesType = NONE
   */
  FieldType();

  /**
   * Create a new FieldType by copying all properties from another
   * FieldType. The frozen state is NOT copied.
   */
  FieldType(const FieldType& other);

  /**
   * Create a new FieldType by copying all properties from another
   * IndexableFieldType. The frozen state is NOT copied.
   */
  explicit FieldType(const lucene::index::IndexableFieldType& ref);

  ~FieldType() override = default;

  // -----------------------------------------------------------------------
  // Getters (override IndexableFieldType)
  // -----------------------------------------------------------------------

  bool stored() const override { return stored_; }
  bool tokenized() const override { return tokenized_; }
  bool storeTermVectors() const override { return storeTermVectors_; }
  bool storeTermVectorOffsets() const override { return storeTermVectorOffsets_; }
  bool storeTermVectorPositions() const override { return storeTermVectorPositions_; }
  bool storeTermVectorPayloads() const override { return storeTermVectorPayloads_; }
  bool omitNorms() const override { return omitNorms_; }
  lucene::index::IndexOptions indexOptions() const override { return indexOptions_; }
  lucene::index::DocValuesType docValuesType() const override { return docValuesType_; }

  // -----------------------------------------------------------------------
  // Setters (throw IllegalStateException if frozen)
  // -----------------------------------------------------------------------

  void setStored(bool value);
  void setTokenized(bool value);
  void setStoreTermVectors(bool value);
  void setStoreTermVectorOffsets(bool value);
  void setStoreTermVectorPositions(bool value);
  void setStoreTermVectorPayloads(bool value);
  void setOmitNorms(bool value);
  void setIndexOptions(lucene::index::IndexOptions value);
  void setDocValuesType(lucene::index::DocValuesType type);

  // -----------------------------------------------------------------------
  // Freeze and state checking
  // -----------------------------------------------------------------------

  /**
   * Prevents future changes. Recommended to call once properties are set.
   */
  void freeze();

 private:
  bool stored_;
  bool tokenized_;
  bool storeTermVectors_;
  bool storeTermVectorOffsets_;
  bool storeTermVectorPositions_;
  bool storeTermVectorPayloads_;
  bool omitNorms_;
  lucene::index::IndexOptions indexOptions_;
  lucene::index::DocValuesType docValuesType_;
  bool frozen_;

  /**
   * Throws IllegalStateException if frozen.
   * Subclasses should call this within setters for additional state.
   */
  void checkIfFrozen() const;
};

}  // namespace lucene::document
