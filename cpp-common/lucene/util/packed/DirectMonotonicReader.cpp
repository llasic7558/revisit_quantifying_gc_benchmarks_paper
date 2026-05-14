// C++ port of org.apache.lucene.util.packed.DirectMonotonicReader (Lucene 9.7.0).
// Phase 2 Task 23.

#include "DirectMonotonicReader.hpp"

#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <limits>
#include <memory>
#include <utility>

namespace lucene::util::packed {

// ---------------------------------------------------------------------------
// Meta construction
// ---------------------------------------------------------------------------

DirectMonotonicReader::Meta DirectMonotonicReader::loadMeta(
    lucene::store::DataInput& metaIn,
    int64_t numValues,
    int blockShift) {
  Meta meta;
  meta.blockShift = blockShift;
  int64_t nb = numValues >> blockShift;
  if ((nb << blockShift) < numValues) {
    nb += 1;
  }
  meta.numBlocks = static_cast<int>(nb);
  meta.mins.resize(meta.numBlocks);
  meta.avgs.resize(meta.numBlocks);
  meta.offsets.resize(meta.numBlocks);
  meta.bpvs.resize(meta.numBlocks);

  for (int i = 0; i < meta.numBlocks; ++i) {
    meta.mins[i]    = metaIn.readLong();
    int32_t avgtBits = metaIn.readInt();
    // reinterpret as float (Java: Float.intBitsToFloat)
    float avgf;
    std::memcpy(&avgf, &avgtBits, sizeof(float));
    meta.avgs[i]    = avgf;
    meta.offsets[i] = metaIn.readLong();
    meta.bpvs[i]    = static_cast<uint8_t>(metaIn.readByte());
  }
  return meta;
}

// ---------------------------------------------------------------------------
// getInstance
// ---------------------------------------------------------------------------

DirectMonotonicReader DirectMonotonicReader::getInstance(
    const Meta& meta,
    std::shared_ptr<lucene::store::RandomAccessInput> data) {
  return DirectMonotonicReader(
      meta.blockShift,
      std::move(data),
      meta.mins,
      meta.avgs,
      meta.offsets,
      meta.bpvs);
}

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

DirectMonotonicReader::DirectMonotonicReader(
    int blockShift,
    std::shared_ptr<lucene::store::RandomAccessInput> data,
    std::vector<int64_t> mins,
    std::vector<float>   avgs,
    std::vector<int64_t> offsets,
    std::vector<uint8_t> bpvs)
    : blockShift_(blockShift),
      blockMask_((1LL << blockShift) - 1),
      data_(std::move(data)),
      mins_(std::move(mins)),
      avgs_(std::move(avgs)),
      offsets_(std::move(offsets)),
      bpvs_(std::move(bpvs)) {}

// ---------------------------------------------------------------------------
// readResidual — read one packed value from the RandomAccessInput.
//
// Bit layout (matches Java's DirectPackedReader* and DirectWriter.encode()):
//   LSB-first within each byte, little-endian multi-byte words.
//   Value at index i occupies bits [i*bpv .. (i+1)*bpv-1] of the byte stream,
//   where bit 0 is the least-significant bit of byte 0.
// ---------------------------------------------------------------------------

int64_t DirectMonotonicReader::readResidual(int blockIdx, int64_t blockLocalIndex) const {
  int bpv = bpvs_[blockIdx];
  if (bpv == 0) return 0LL;

  int64_t dataOffset = offsets_[blockIdx];

  if (bpv == 64) {
    // 8 bytes per value, LE 64-bit long
    int64_t bytePos = dataOffset + blockLocalIndex * 8LL;
    return data_->readLong(bytePos);
  }

  // General case: LSB-first (LE) bit packing.
  // Value i starts at bit position i*bpv.
  int64_t bitStart = blockLocalIndex * static_cast<int64_t>(bpv);
  int64_t byteStart = bitStart >> 3;
  int     bitOffset = static_cast<int>(bitStart & 7);  // bit offset within byte byteStart
  int     bytesNeeded = (bitOffset + bpv + 7) / 8;

  int64_t absBase = dataOffset + byteStart;

  // Accumulate bytes in LE order (low byte first) into acc.
  uint64_t acc = 0;
  for (int i = 0; i < bytesNeeded; ++i) {
    acc |= static_cast<uint64_t>(static_cast<uint8_t>(data_->readByte(absBase + i)))
           << (i * 8);
  }

  // Shift right by bitOffset to align value to bit 0, then mask.
  uint64_t mask = (1ULL << bpv) - 1;
  return static_cast<int64_t>((acc >> bitOffset) & mask);
}

// ---------------------------------------------------------------------------
// get
// ---------------------------------------------------------------------------

int64_t DirectMonotonicReader::get(int64_t index) const {
  const int block = static_cast<int>(index >> blockShift_);
  const int64_t blockIndex = index & blockMask_;
  const int64_t delta = readResidual(block, blockIndex);
  return mins_[block] + static_cast<int64_t>(avgs_[block] * static_cast<float>(blockIndex)) + delta;
}

// ---------------------------------------------------------------------------
// getBounds — for fast binary search without hitting RandomAccessInput
// ---------------------------------------------------------------------------

std::pair<int64_t,int64_t> DirectMonotonicReader::getBounds(int64_t index) const {
  const int block = static_cast<int>(index >> blockShift_);
  const int64_t blockIndex = index & blockMask_;
  const int64_t lowerBound =
      mins_[block] + static_cast<int64_t>(avgs_[block] * static_cast<float>(blockIndex));
  const int bpv = bpvs_[block];
  if (bpv == 64) {
    return {std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max()};
  }
  const int64_t upperBound = lowerBound + ((1LL << bpv) - 1);
  if (upperBound < lowerBound) {
    // overflow
    return {std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max()};
  }
  return {lowerBound, upperBound};
}

// ---------------------------------------------------------------------------
// binarySearch
// ---------------------------------------------------------------------------

int64_t DirectMonotonicReader::binarySearch(int64_t fromIndex,
                                             int64_t toIndex,
                                             int64_t key) const {
  int64_t lo = fromIndex;
  int64_t hi = toIndex - 1;

  while (lo <= hi) {
    const int64_t mid = static_cast<int64_t>(
        (static_cast<uint64_t>(lo) + static_cast<uint64_t>(hi)) >> 1);
    auto [lb, ub] = getBounds(mid);
    if (ub < key) {
      lo = mid + 1;
    } else if (lb > key) {
      hi = mid - 1;
    } else {
      const int64_t midVal = get(mid);
      if (midVal < key) {
        lo = mid + 1;
      } else if (midVal > key) {
        hi = mid - 1;
      } else {
        return mid;
      }
    }
  }
  return -1 - lo;
}

}  // namespace lucene::util::packed
