#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "DocValuesType.hpp"
#include "IndexOptions.hpp"
#include "../BytesRef.hpp"

// Forward declarations of analysis types (created in Phase 5 Task 4)
namespace lucene::analysis {
class Analyzer;
class TokenStream;
}  // namespace lucene::analysis

namespace lucene::index {

/**
 * Abstract interface describing the properties of a field.
 * Mirrors Apache Lucene 9.7.0 IndexableFieldType.
 */
class IndexableFieldType {
 public:
  virtual ~IndexableFieldType() = default;

  /** True if the field's value should be stored */
  virtual bool stored() const = 0;

  /**
   * True if this field's value should be analyzed by the Analyzer.
   * Has no effect if indexOptions() returns IndexOptions::NONE.
   */
  virtual bool tokenized() const = 0;

  /**
   * True if this field's indexed form should also be stored into term vectors.
   * This option is illegal if indexOptions() returns IndexOptions::NONE.
   */
  virtual bool storeTermVectors() const = 0;

  /**
   * True if this field's token character offsets should also be stored into
   * term vectors. This option is illegal if storeTermVectors() is false.
   */
  virtual bool storeTermVectorOffsets() const = 0;

  /**
   * True if this field's token positions should also be stored into the term
   * vectors. This option is illegal if storeTermVectors() is false.
   */
  virtual bool storeTermVectorPositions() const = 0;

  /**
   * True if this field's token payloads should also be stored into the term
   * vectors. This option is illegal if storeTermVectors() is false.
   */
  virtual bool storeTermVectorPayloads() const = 0;

  /**
   * True if normalization values should be omitted for the field.
   * This saves memory but at the expense of scoring quality.
   */
  virtual bool omitNorms() const = 0;

  /** IndexOptions describing what should be recorded into the inverted index */
  virtual IndexOptions indexOptions() const = 0;

  /** DocValuesType: how the field's value will be indexed into docValues */
  virtual DocValuesType docValuesType() const = 0;
};

/**
 * Abstract interface representing a single field for indexing.
 * IndexWriter consumes Iterable<IndexableField> as a document.
 * Mirrors Apache Lucene 9.7.0 IndexableField.
 */
class IndexableField {
 public:
  virtual ~IndexableField() = default;

  /** Field name */
  virtual const std::string& name() const = 0;

  /** IndexableFieldType describing the properties of this field */
  virtual const IndexableFieldType& fieldType() const = 0;

  /**
   * Creates the TokenStream used for indexing this field.
   * Implementations should use the given Analyzer to create the TokenStreams.
   *
   * @param analyzer Analyzer that should be used to create the TokenStreams from
   * @param reuse TokenStream for a previous instance of this field name.
   *     This allows custom field types that do not use the analyzer to still
   *     have good performance. Note: the passed-in type may be inappropriate,
   *     for example if you mix up different types of Fields for the same field
   *     name. So it's the responsibility of the implementation to check.
   * @return TokenStream value for indexing the document. Should always return
   *     a non-null value if the field is to be indexed.
   */
  virtual std::shared_ptr<lucene::analysis::TokenStream> tokenStream(
      lucene::analysis::Analyzer& analyzer,
      std::shared_ptr<lucene::analysis::TokenStream> reuse) = 0;

  /** Returns binaryValue if this field has a binary value, nullptr otherwise */
  virtual lucene::util::BytesRef binaryValue() const = 0;

  /** Returns stringValue if this field has a string value, nullptr otherwise */
  virtual const std::string* stringValue() const = 0;

  /** Returns numericValue as int64_t if available */
  virtual std::optional<int64_t> numericValueLong() const = 0;

  /** Returns numericValue as double if available */
  virtual std::optional<double> numericValueDouble() const = 0;
};

}  // namespace lucene::index
