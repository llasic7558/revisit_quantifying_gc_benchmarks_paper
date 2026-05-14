#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <stdexcept>

#include "DocValuesType.hpp"
#include "IndexOptions.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FieldInfo.
// Describes a single document field: its indexing options, docvalues type,
// and various flags such as norms, payloads, and term vectors.
//
// VectorEncoding and VectorSimilarityFunction are deferred (Phase 2 Task 3
// treats them as opaque / unused). The constructor takes vectorDimension only;
// vector encoding/similarity getters return placeholder values.

namespace lucene::index {

class FieldInfo {
 public:
  /**
   * Sole constructor — mirrors the Java FieldInfo(String, int, boolean, boolean,
   * boolean, IndexOptions, DocValuesType, long, Map<String,String>,
   * int, int, int, int, VectorEncoding, VectorSimilarityFunction, boolean).
   *
   * VectorEncoding and VectorSimilarityFunction are omitted (deferred).
   * softDeletesField defaults to false; callers that need it should use
   * the overload below.
   */
  FieldInfo(std::string name,
            int number,
            bool storeTermVector,
            bool omitNorms,
            bool storePayloads,
            IndexOptions indexOptions,
            DocValuesType docValuesType,
            int64_t dvGen,
            std::map<std::string, std::string> attributes,
            int pointDimensionCount,
            int pointIndexDimensionCount,
            int pointNumBytes,
            int vectorDimension,
            bool softDeletesField = false);

  // -----------------------------------------------------------------------
  // Public accessors (mirrors Java getters)
  // -----------------------------------------------------------------------

  const std::string& getName() const { return name_; }
  int getFieldNumber() const { return number_; }

  IndexOptions getIndexOptions() const { return indexOptions_; }
  DocValuesType getDocValuesType() const { return docValuesType_; }
  int64_t getDocValuesGen() const { return dvGen_; }

  bool omitsNorms() const { return omitNorms_; }
  bool hasNorms() const {
    return indexOptions_ != IndexOptions::NONE && !omitNorms_;
  }
  bool hasPayloads() const { return storePayloads_; }
  bool hasVectors() const { return storeTermVector_; }
  bool hasVectorValues() const { return vectorDimension_ > 0; }

  int getPointDimensionCount() const { return pointDimensionCount_; }
  int getPointIndexDimensionCount() const { return pointIndexDimensionCount_; }
  int getPointNumBytes() const { return pointNumBytes_; }
  int getVectorDimension() const { return vectorDimension_; }

  bool isSoftDeletesField() const { return softDeletesField_; }

  /** Returns attribute value or empty string if not found. */
  std::string getAttribute(const std::string& key) const {
    auto it = attributes_.find(key);
    if (it == attributes_.end()) return {};
    return it->second;
  }

  std::string putAttribute(const std::string& key, const std::string& value) {
    std::string old = getAttribute(key);
    attributes_[key] = value;
    return old;
  }

  const std::map<std::string, std::string>& attributes() const {
    return attributes_;
  }

 private:
  // Mirrors Java checkConsistency() — throws std::invalid_argument on error.
  void checkConsistency() const;

  std::string name_;
  int number_;

  IndexOptions indexOptions_;
  DocValuesType docValuesType_;
  int64_t dvGen_;

  bool storeTermVector_;
  bool omitNorms_;
  bool storePayloads_;

  int pointDimensionCount_;
  int pointIndexDimensionCount_;
  int pointNumBytes_;

  int vectorDimension_;
  bool softDeletesField_;

  std::map<std::string, std::string> attributes_;
};

}  // namespace lucene::index
