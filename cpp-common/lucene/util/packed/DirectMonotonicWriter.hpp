#pragma once

// C++ port of org.apache.lucene.util.packed.DirectMonotonicWriter (Lucene 9.7.0).
// Writes monotonically-increasing sequences by splitting into blocks,
// computing average slope per block, and encoding deltas via DirectWriter.
//
// Phase 4 Task 10.

#include <cstdint>
#include <vector>

namespace lucene::store {
class IndexOutput;
}  // namespace lucene::store

namespace lucene::util::packed {

/**
 * Write monotonically-increasing sequences of integers. This writer splits data
 * into blocks and then for each block, computes the average slope, the minimum
 * value and only encode the delta from the expected value using a DirectWriter.
 *
 * Mirrors DirectMonotonicReader for read-side counterpart.
 */
class DirectMonotonicWriter {
 public:
  static constexpr int MIN_BLOCK_SHIFT = 2;
  static constexpr int MAX_BLOCK_SHIFT = 22;

  /**
   * Create a new writer for monotonic values.
   *
   * @param metaOut  Stream to write metadata (mins, avgs, offsets, bpvs).
   * @param dataOut  Stream to write encoded data.
   * @param numValues Total count of values to be added (for validation).
   * @param blockShift Log2 of block size (number of values per block).
   *                   Must be in [MIN_BLOCK_SHIFT, MAX_BLOCK_SHIFT].
   */
  DirectMonotonicWriter(lucene::store::IndexOutput& metaOut,
                        lucene::store::IndexOutput& dataOut,
                        int64_t numValues,
                        int blockShift);

  DirectMonotonicWriter(const DirectMonotonicWriter&) = delete;
  DirectMonotonicWriter& operator=(const DirectMonotonicWriter&) = delete;

  /**
   * Add a value. Values must come in monotonically increasing order.
   * Data might not reach storage until finish() is called.
   *
   * @throws IllegalArgumentException if values are not in order
   * @throws IOException on write error
   */
  void add(int64_t v);

  /**
   * Flush all remaining data and write final metadata.
   * Must be called exactly once after all values have been added.
   *
   * @throws IllegalStateException if wrong number of values were added
   * @throws IOException on write error
   */
  void finish();

  /**
   * Factory method; returns new DirectMonotonicWriter instance.
   * Same as constructor but provided for API compatibility with Java.
   */
  static DirectMonotonicWriter getInstance(lucene::store::IndexOutput& metaOut,
                                           lucene::store::IndexOutput& dataOut,
                                           int64_t numValues,
                                           int blockShift) {
    return DirectMonotonicWriter(metaOut, dataOut, numValues, blockShift);
  }

 private:
  void flush();

  lucene::store::IndexOutput& meta_;
  lucene::store::IndexOutput& data_;
  int64_t numValues_;
  int blockShift_;
  int blockSize_;
  int64_t baseDataPointer_;

  std::vector<int64_t> buffer_;
  int bufferSize_{0};
  int64_t count_{0};
  int64_t previous_{INT64_MIN};
  bool finished_{false};
};

}  // namespace lucene::util::packed
