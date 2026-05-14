#pragma once

#include <cstdint>
#include <string>
#include <utility>

#include "IndexOptions.hpp"

namespace lucene::index {

/**
 * Tracks the state of the current field during document inversion.
 * Used by TermsHashPerField to update per-field stats and by similarity
 * computations during indexing.
 *
 * Minimal port of org.apache.lucene.index.FieldInvertState for Phase 5.
 * Single-threaded; no locking.
 */
class FieldInvertState {
 public:
  explicit FieldInvertState(std::string fieldName,
                            IndexOptions indexOptions = IndexOptions::DOCS_AND_FREQS_AND_POSITIONS)
      : fieldName_(std::move(fieldName)),
        indexOptions_(indexOptions) {}

  // -----------------------------------------------------------------------
  // State reset between documents
  // -----------------------------------------------------------------------
  void reset() {
    position = -1;
    length = 0;
    numOverlap = 0;
    offset = 0;
    maxTermFrequency = 0;
    uniqueTermCount = 0;
    lastStartOffset = 0;
    lastPosition = 0;
  }

  // -----------------------------------------------------------------------
  // Accessors
  // -----------------------------------------------------------------------
  const std::string& getFieldName() const { return fieldName_; }
  IndexOptions getIndexOptions() const { return indexOptions_; }

  // -----------------------------------------------------------------------
  // Mutable state (public, mirrors Java's public fields in FieldInvertState)
  // -----------------------------------------------------------------------
  int32_t position        = -1;   ///< current token position
  int32_t length          = 0;    ///< number of tokens in the field
  int32_t numOverlap      = 0;    ///< tokens with positionIncrement == 0
  int32_t offset          = 0;    ///< current character offset
  int32_t maxTermFrequency = 0;   ///< max freq of any term in this field
  int32_t uniqueTermCount  = 0;   ///< unique term count in the field
  int32_t lastStartOffset  = 0;   ///< last token start offset (for offset gaps)
  int32_t lastPosition     = 0;   ///< last token position (for position gaps)

 private:
  std::string   fieldName_;
  IndexOptions  indexOptions_;
};

}  // namespace lucene::index
