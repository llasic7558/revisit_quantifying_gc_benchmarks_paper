#pragma once

// C++ port of org.apache.lucene.util.packed.DirectMonotonicReader (Lucene 9.7.0).
// Read-side only.  Uses RandomAccessInput slices (no sequential DataInput).
//
// Phase 2 Task 23.

#include <cstdint>
#include <memory>
#include <vector>
#include <utility>

#include "../../store/DataInput.hpp"
#include "../../store/RandomAccessInput.hpp"

namespace lucene::util::packed {

/**
 * Reads monotonically increasing long values encoded by DirectMonotonicWriter.
 *
 * Each block stores:
 *   min   : int64  (minimum value in block)
 *   avg   : float  (average slope, stored as Float.intBitsToFloat(readInt()))
 *   offset: int64  (byte offset within the RandomAccessInput data slice)
 *   bpv   : byte   (bits per value for residuals; 0 means all values equal min+avg*i)
 *
 * get(index) = min[block] + (long)(avg[block] * blockIndex) + residual
 */
class DirectMonotonicReader {
 public:
  // -------------------------------------------------------------------------
  // Meta — in-memory metadata loaded from the .fdm stream
  // -------------------------------------------------------------------------
  struct Meta {
    int blockShift{0};
    int numBlocks{0};
    std::vector<int64_t> mins;
    std::vector<float>   avgs;
    std::vector<int64_t> offsets;
    std::vector<uint8_t> bpvs;
  };

  /**
   * Load metadata from metaIn.
   * Mirrors DirectMonotonicReader.loadMeta(IndexInput, long, int).
   */
  static Meta loadMeta(lucene::store::DataInput& metaIn,
                       int64_t numValues,
                       int blockShift);

  /**
   * Create a reader that uses the given RandomAccessInput data slice.
   * The slice must remain alive as long as the reader is used.
   */
  static DirectMonotonicReader getInstance(const Meta& meta,
                                           std::shared_ptr<lucene::store::RandomAccessInput> data);

  /** Get the value at the given index. */
  int64_t get(int64_t index) const;

  /**
   * Binary-search for key in [fromIndex, toIndex).
   * Returns index of key, or -(insertionPoint+1) if not found.
   * Mirrors DirectMonotonicReader.binarySearch().
   */
  int64_t binarySearch(int64_t fromIndex, int64_t toIndex, int64_t key) const;

 private:
  DirectMonotonicReader(int blockShift,
                        std::shared_ptr<lucene::store::RandomAccessInput> data,
                        std::vector<int64_t> mins,
                        std::vector<float>   avgs,
                        std::vector<int64_t> offsets,
                        std::vector<uint8_t> bpvs);

  /** Read one residual value at bit position (offsetInBits + index*bpv). */
  int64_t readResidual(int blockIdx, int64_t blockLocalIndex) const;

  /** Lower/upper bounds for get(index) without reading residuals. */
  std::pair<int64_t,int64_t> getBounds(int64_t index) const;

  int blockShift_{0};
  int64_t blockMask_{0};
  std::shared_ptr<lucene::store::RandomAccessInput> data_;
  std::vector<int64_t> mins_;
  std::vector<float>   avgs_;
  std::vector<int64_t> offsets_;  // byte offsets within data_
  std::vector<uint8_t> bpvs_;
};

}  // namespace lucene::util::packed
