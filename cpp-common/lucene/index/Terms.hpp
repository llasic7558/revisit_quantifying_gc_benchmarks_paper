#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.Terms.
// Expanded in Phase 2 Task 17 with the full API surface needed by FieldReader.
// Task 18: TermsEnum included rather than forward-declared.

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>

#include "../BytesRef.hpp"
#include "TermsEnum.hpp"

namespace lucene::index {

/**
 * Abstract access to a field's terms.
 * Mirrors org.apache.lucene.index.Terms.
 */
class Terms {
 public:
  virtual ~Terms() = default;

  /**
   * Returns an iterator over all terms in lexicographic order.
   * Concrete implementation: SegmentTermsEnum (Task 18).
   */
  virtual std::shared_ptr<TermsEnum> iterator() {
    throw std::logic_error("Terms::iterator() not yet implemented");
  }

  /** Number of unique terms in the field, or -1 if unknown. */
  virtual int64_t size() { return -1; }

  /** Sum of all term frequencies (total token count). */
  virtual int64_t getSumTotalTermFreq() { return -1; }

  /** Sum of doc frequencies (total postings count). */
  virtual int64_t getSumDocFreq() { return -1; }

  /** Number of documents that have at least one term in this field. */
  virtual int getDocCount() { return -1; }

  /** Returns the minimum term, or nullopt if unavailable. */
  virtual std::optional<lucene::BytesRef> getMin() { return std::nullopt; }

  /** Returns the maximum term, or nullopt if unavailable. */
  virtual std::optional<lucene::BytesRef> getMax() { return std::nullopt; }

  /** Returns true if the field has term frequencies. */
  virtual bool hasFreqs() { return false; }

  /** Returns true if the field has term offsets. */
  virtual bool hasOffsets() { return false; }

  /** Returns true if the field has term positions. */
  virtual bool hasPositions() { return false; }

  /** Returns true if the field has term payloads. */
  virtual bool hasPayloads() { return false; }
};

}  // namespace lucene::index
