#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../util/ByteBlockPool.hpp"
#include "../util/BytesRefHash.hpp"
#include "../util/Counter.hpp"
#include "../util/IntBlockPool.hpp"
#include "IndexOptions.hpp"
#include "ParallelPostingsArray.hpp"

namespace lucene::index {

class ByteSliceReader;  // forward declaration

/**
 * Abstract per-field term hash.
 * Manages a BytesRefHash for term deduplication (keyed on term text) and
 * per-term byte streams (slice-linked lists in the ByteBlockPool).
 *
 * Subclasses implement:
 *   newTerm(termID, docID)     — called when a term is seen for the first time
 *   addTerm(termID, docID)     — called when a previously-seen term appears again
 *   newPostingsArray()         — called when postingsArray is created/resized
 *   createPostingsArray(size)  — factory for the concrete array type
 *
 * Phase 5 simplification: single-threaded; no synchronized blocks.
 * Mirrors org.apache.lucene.index.TermsHashPerField (Lucene 9.7.0).
 */
class TermsHashPerField {
 public:
  /**
   * @param streamCount    streams per term (1 = doc+freq only, 2 = doc+freq + prox)
   * @param intPool        pool for stream address integers
   * @param bytePool       pool for posting bytes (slice-linked)
   * @param termBytePool   pool for term text bytes (may equal bytePool)
   * @param bytesUsed      shared RAM counter
   * @param nextPerField   chained secondary per-field (may be null)
   * @param fieldName      field name
   * @param indexOptions   indexing mode
   */
  TermsHashPerField(int32_t streamCount,
                    std::shared_ptr<lucene::util::IntBlockPool>  intPool,
                    std::shared_ptr<lucene::util::ByteBlockPool> bytePool,
                    std::shared_ptr<lucene::util::ByteBlockPool> termBytePool,
                    std::shared_ptr<lucene::util::Counter>       bytesUsed,
                    std::shared_ptr<TermsHashPerField>           nextPerField,
                    std::string                                  fieldName,
                    IndexOptions                                 indexOptions);

  virtual ~TermsHashPerField() = default;

  // -----------------------------------------------------------------------
  // Public lifecycle
  // -----------------------------------------------------------------------

  /**
   * Add a term to the hash for the given docID.
   * Calls newTerm() the first time a term is encountered, addTerm() on repeats.
   * Returns the termID (>= 0).
   */
  int32_t add(const lucene::BytesRef& termBytes, int32_t docID);

  /** Finish processing all tokens for the current document. */
  void finish();

  /** Reset the per-field hash for the next segment. */
  void reset();

  // -----------------------------------------------------------------------
  // Slice writer helpers (used by concrete subclasses to write posting data)
  // -----------------------------------------------------------------------

  /** Write a single byte to the given stream for the current term. */
  void writeByte(int32_t stream, uint8_t b);

  /** Write a byte array to the given stream for the current term. */
  void writeBytes(int32_t stream, const uint8_t* b, int32_t offset, int32_t len);

  /** Write a variable-length int32 to the given stream for the current term. */
  void writeVInt(int32_t stream, int32_t i);

  // -----------------------------------------------------------------------
  // Flush / sort helpers
  // -----------------------------------------------------------------------

  /** Sort term IDs lexicographically.  Must be called before getSortedTermIDs(). */
  void sortTerms();

  /** Returns the sorted term IDs.  sortTerms() must have been called first. */
  const std::vector<int32_t>& getSortedTermIDs() const;

  /** Reset sort state + re-enable add(). */
  void reinitHash();

  /** Number of unique terms seen in this field so far. */
  int32_t getNumTerms() const;

  /**
   * Retrieve the term text for the given termID.
   * Valid only after terms have been added (before reset).
   * Used by FreqProxTermsEnum to reconstruct BytesRef from termID.
   */
  lucene::BytesRef getTerm(int32_t termID) const;

  /** Field name. */
  const std::string& getFieldName() const { return fieldName_; }

  /** IndexOptions. */
  IndexOptions getIndexOptions() const { return indexOptions_; }

  /** Chained secondary per-field (may be null). */
  std::shared_ptr<TermsHashPerField> getNextPerField() const { return nextPerField_; }

  // -----------------------------------------------------------------------
  // Reader helper (used by flush to read back posting bytes)
  // -----------------------------------------------------------------------

  /**
   * Initialise a ByteSliceReader to read stream `stream` for term `termID`.
   * The reader points at the first byte of the first slice for that stream.
   */
  void initReader(ByteSliceReader& reader, int32_t termID, int32_t stream) const;

  // -----------------------------------------------------------------------
  // Accessible state (public so subclasses can read it directly)
  // -----------------------------------------------------------------------
  std::shared_ptr<ParallelPostingsArray> postingsArray_;

 protected:
  // Subclass hooks.
  virtual void newTerm(int32_t termID, int32_t docID) = 0;
  virtual void addTerm(int32_t termID, int32_t docID) = 0;
  virtual void newPostingsArray() = 0;
  virtual std::shared_ptr<ParallelPostingsArray> createPostingsArray(int32_t size) = 0;

  // Pool references (accessible to subclasses for slice writing).
  std::shared_ptr<lucene::util::IntBlockPool>  intPool_;
  std::shared_ptr<lucene::util::ByteBlockPool> bytePool_;

  // The current stream-address buffer and its offset within intPool_.
  // Set by add() before calling newTerm()/addTerm() so that writeByte()
  // and writeVInt() can use them immediately.
  int32_t* termStreamAddressBuffer_ = nullptr;
  int32_t  streamAddressOffset_     = 0;

 private:
  static constexpr int32_t HASH_INIT_SIZE = 4;

  std::shared_ptr<lucene::util::ByteBlockPool> termBytePool_;
  std::shared_ptr<lucene::util::Counter>       bytesUsed_;
  std::shared_ptr<TermsHashPerField>           nextPerField_;
  const int32_t                                streamCount_;
  const std::string                            fieldName_;
  const IndexOptions                           indexOptions_;

  // Term text hash (dedup).
  std::shared_ptr<lucene::util::BytesRefHash>  bytesHash_;

  // Sort output (populated by sortTerms()).
  std::vector<int32_t> sortedTermIDs_;

  // Whether the secondary per-field should be called.
  bool doNextCall_ = false;

  // -----------------------------------------------------------------------
  // Private helpers
  // -----------------------------------------------------------------------
  void initStreamSlices(int32_t termID, int32_t docID);
  int32_t positionStreamSlice(int32_t termID, int32_t docID);
};

}  // namespace lucene::index
