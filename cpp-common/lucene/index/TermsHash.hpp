#pragma once

#include <memory>
#include <string>

#include "../util/ByteBlockPool.hpp"
#include "../util/Counter.hpp"
#include "../util/IntBlockPool.hpp"
#include "FieldInfo.hpp"
#include "FieldInvertState.hpp"
#include "IndexOptions.hpp"

namespace lucene::index {

class TermsHashPerField;  // forward declaration

/**
 * Abstract per-segment term hash table.
 * Owns a ByteBlockPool (posting bytes) and an IntBlockPool (stream addresses),
 * and optionally chains to a secondary TermsHash (for term vectors).
 *
 * Phase 5 simplification: single-threaded, no synchronized blocks.
 *
 * Mirrors org.apache.lucene.index.TermsHash (Lucene 9.7.0).
 */
class TermsHash {
 public:
  /**
   * @param bytesUsed        shared RAM counter
   * @param termBytePool     byte pool for term text (shared with secondary if chained).
   *                         If nullptr a fresh DirectAllocator pool is created.
   * @param nextTermsHash    optional secondary (e.g. term vector consumer); may be null
   */
  TermsHash(std::shared_ptr<lucene::util::Counter> bytesUsed,
            std::shared_ptr<lucene::util::ByteBlockPool> termBytePool,
            std::shared_ptr<TermsHash> nextTermsHash);

  virtual ~TermsHash() = default;

  // -----------------------------------------------------------------------
  // Lifecycle
  // -----------------------------------------------------------------------

  /** Abort: reset all pools; propagate to secondary. */
  virtual void abort();

  /** Clear all accumulated state (reset pools without reuse). */
  virtual void reset();

  /** Called before processing a new document. */
  virtual void startDocument();

  /** Called after all fields of a document have been processed. */
  virtual void finishDocument(int32_t docID);

  // -----------------------------------------------------------------------
  // Abstract factory — subclasses override to return concrete per-field objects
  // -----------------------------------------------------------------------
  virtual std::shared_ptr<TermsHashPerField> addField(
      FieldInvertState& invertState, FieldInfo& fieldInfo) = 0;

  // -----------------------------------------------------------------------
  // Accessors for subclasses and TermsHashPerField
  // -----------------------------------------------------------------------
  std::shared_ptr<lucene::util::ByteBlockPool> termBytePool() const { return termBytePool_; }
  std::shared_ptr<lucene::util::ByteBlockPool> bytePool()     const { return bytePool_; }
  std::shared_ptr<lucene::util::IntBlockPool>  intPool()      const { return intPool_; }
  std::shared_ptr<lucene::util::Counter>       bytesUsed()    const { return bytesUsed_; }
  std::shared_ptr<TermsHash>                   next()         const { return nextTermsHash_; }

 protected:
  std::shared_ptr<lucene::util::ByteBlockPool> bytePool_;
  std::shared_ptr<lucene::util::ByteBlockPool> termBytePool_;
  std::shared_ptr<lucene::util::IntBlockPool>  intPool_;
  std::shared_ptr<TermsHash>                   nextTermsHash_;
  std::shared_ptr<lucene::util::Counter>       bytesUsed_;
};

}  // namespace lucene::index
