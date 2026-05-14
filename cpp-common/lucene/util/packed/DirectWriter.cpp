// C++ port of org.apache.lucene.util.packed.DirectWriter (Lucene 9.7.0).
// Phase 4 Task 10.
//
// Bit-packing format: LSB-first within each byte, LE multi-byte values.
// This matches Java's DirectPackedReader* and DirectWriter.encode() exactly.

#include "DirectWriter.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../../IOException.hpp"
#include "../../store/IndexOutput.hpp"

namespace lucene::util::packed {

static constexpr int SUPPORTED_BITS[] = {1, 2, 4, 8, 12, 16, 20, 24, 28,
                                          32, 40, 48, 56, 64};

DirectWriter::DirectWriter(lucene::store::DataOutput* out, int64_t numValues, int bpv)
    : out_(out), numValues_(numValues), bitsPerValue_(bpv) {}

void DirectWriter::add(int64_t v) {
  uint64_t uv = static_cast<uint64_t>(v) & ((bitsPerValue_ == 64)
                                             ? ~0ULL
                                             : ((1ULL << bitsPerValue_) - 1));
  // Accumulate bits LSB-first into pending_ (treated as a LE word).
  // pending_ holds the bits written so far for the current "group" of values.
  // Each call appends bpv bits at position pendingBits_ from the low end.
  pending_ |= uv << pendingBits_;
  pendingBits_ += bitsPerValue_;

  // Flush complete bytes from the low end of pending_, LSB first.
  while (pendingBits_ >= 8) {
    out_->writeByte(static_cast<uint8_t>(pending_ & 0xFF));
    pending_ >>= 8;
    pendingBits_ -= 8;
  }

  count_++;
}

void DirectWriter::finish() {
  if (count_ != numValues_) {
    throw lucene::IllegalStateException(
        "DirectWriter.finish with wrong count: expected " +
        std::to_string(numValues_) + " got " + std::to_string(count_));
  }
  if (finished_) {
    throw lucene::IllegalStateException("#finish has been called already");
  }
  // Flush any remaining bits (the partial byte), LSB-aligned.
  if (pendingBits_ > 0) {
    out_->writeByte(static_cast<uint8_t>(pending_ & 0xFF));
    pending_ = 0;
    pendingBits_ = 0;
  }
  finished_ = true;
}

int DirectWriter::bitsRequired(int64_t maxValue) {
  if (maxValue < 0) return 64;
  int b = 0;
  int64_t v = maxValue;
  while (v > 0) { b++; v >>= 1; }
  return b == 0 ? 1 : b;
}

int DirectWriter::roundBits(int bitsRequired) {
  for (int b : SUPPORTED_BITS) if (b >= bitsRequired) return b;
  throw lucene::IllegalArgumentException("width > 64");
}

}  // namespace lucene::util::packed
