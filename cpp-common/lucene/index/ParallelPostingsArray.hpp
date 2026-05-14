#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::index {

/**
 * Abstract base class for per-term postings arrays.
 * Used during indexing to accumulate per-term state (frequencies, last doc IDs, etc.)
 * for all terms in a single field.
 *
 * Arrays grow by doubling via the grow() method.
 *
 * Mirrors Apache Lucene 9.7.0 ParallelPostingsArray.
 */
class ParallelPostingsArray {
 public:
  static constexpr int32_t BYTES_PER_POSTING = 3 * 4;  // textStarts + addressOffset + byteStarts

  int32_t size;
  std::vector<int32_t> textStarts;      // maps term ID to the term's text start in the bytesHash
  std::vector<int32_t> addressOffset;   // maps term ID to current stream address
  std::vector<int32_t> byteStarts;      // maps term ID to stream start offset in the byte pool

  explicit ParallelPostingsArray(int32_t size);
  virtual ~ParallelPostingsArray();

  /**
   * Returns the number of bytes per posting (entry in all arrays).
   * Base implementation returns BYTES_PER_POSTING (12 bytes);
   * subclasses override to add their extra fields.
   */
  virtual int32_t bytesPerPosting() const { return BYTES_PER_POSTING; }

  /**
   * Create a fresh instance of the same concrete type with the new size.
   * Must be implemented by subclasses.
   */
  virtual std::shared_ptr<ParallelPostingsArray> newInstance(int32_t newSize) = 0;

  /**
   * Copy the first numToCopy entries from this array into to.
   * Both arrays must be of compatible concrete types.
   * Base implementation copies the base arrays; subclasses override to also copy their own.
   */
  virtual void copyTo(ParallelPostingsArray& to, int32_t numToCopy);

  /**
   * Grow this array by doubling.
   * Returns a fresh array of approximately double the size with entries copied.
   */
  std::shared_ptr<ParallelPostingsArray> grow();
};

}  // namespace lucene::index
