#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "ParallelPostingsArray.hpp"

namespace lucene::index {

/**
 * Concrete subclass of ParallelPostingsArray for indexed terms with frequency,
 * position, and offset information.
 *
 * Includes per-term arrays for:
 *   - termFreqs: current frequency for the term in the current document
 *   - lastDocIDs: last document ID this term appeared in
 *   - lastDocCodes: delta-encoded last document ID code
 *   - lastPositions: last position written for this term (if positions indexed)
 *   - lastOffsets: last end offset written for this term (if offsets indexed)
 *
 * Mirrors the inner FreqProxPostingsArray class in Apache Lucene 9.7.0
 * FreqProxTermsWriterPerField.
 */
class FreqProxPostingsArray : public ParallelPostingsArray {
 public:
  // Control flags for what data is tracked
  bool writeFreqs;    // if true, termFreqs[] is allocated and tracked
  bool writeProx;     // if true, lastPositions[] is allocated and tracked
  bool writeOffsets;  // if true, lastOffsets[] is allocated and tracked

  // Per-term arrays (always allocated to size)
  std::vector<int32_t> termFreqs;      // current freq for the term in current doc
  std::vector<int32_t> lastDocIDs;     // last docID this term appeared in
  std::vector<int32_t> lastDocCodes;   // delta-encoded last docID code
  std::vector<int32_t> lastPositions;  // last position written for this term
  std::vector<int32_t> lastOffsets;    // last endOffset written for this term

  /**
   * Construct a FreqProxPostingsArray with the given size and indexing options.
   *
   * @param size           number of terms this array will hold
   * @param writeFreqs     if true, allocate and track termFreqs array
   * @param writeProx      if true, allocate and track lastPositions (and possibly lastOffsets)
   * @param writeOffsets   if true, allocate and track lastOffsets (only valid if writeProx is true)
   */
  FreqProxPostingsArray(int32_t size, bool writeFreqs, bool writeProx, bool writeOffsets);

  /**
   * Returns the total bytes per posting for this concrete type.
   * Includes base BYTES_PER_POSTING (12) plus per-term overhead.
   *
   * Formula (matching Java):
   *   base + 2*4 (lastDocIDs + lastDocCodes)
   *   + (writeProx ? 4 : 0)    (lastPositions)
   *   + (writeOffsets ? 4 : 0) (lastOffsets, only if writeProx is true)
   *   + (writeFreqs ? 4 : 0)   (termFreqs)
   */
  int32_t bytesPerPosting() const override;

  /**
   * Create a fresh instance of FreqProxPostingsArray with the given size,
   * preserving the writeFreqs, writeProx, writeOffsets flags.
   */
  std::shared_ptr<ParallelPostingsArray> newInstance(int32_t newSize) override;

  /**
   * Copy the first numToCopy entries from this array into to.
   * Both must be FreqProxPostingsArray instances.
   * First calls the parent copyTo(), then copies all per-term arrays.
   */
  void copyTo(ParallelPostingsArray& to, int32_t numToCopy) override;
};

}  // namespace lucene::index
