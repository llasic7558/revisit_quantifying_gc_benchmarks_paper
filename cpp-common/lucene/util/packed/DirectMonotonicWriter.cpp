// C++ port of org.apache.lucene.util.packed.DirectMonotonicWriter (Lucene 9.7.0).
// Phase 4 Task 10.

#include "DirectMonotonicWriter.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../../IOException.hpp"
#include "../../store/IndexOutput.hpp"
#include "DirectWriter.hpp"

namespace lucene::util::packed {

DirectMonotonicWriter::DirectMonotonicWriter(lucene::store::IndexOutput& metaOut,
                                             lucene::store::IndexOutput& dataOut,
                                             int64_t numValues,
                                             int blockShift)
    : meta_(metaOut),
      data_(dataOut),
      numValues_(numValues),
      blockShift_(blockShift),
      blockSize_(1 << blockShift),
      baseDataPointer_(dataOut.getFilePointer()) {
  if (blockShift < MIN_BLOCK_SHIFT || blockShift > MAX_BLOCK_SHIFT) {
    throw lucene::IllegalArgumentException(
        "blockShift must be in [" + std::to_string(MIN_BLOCK_SHIFT) + "-" +
        std::to_string(MAX_BLOCK_SHIFT) + "], got " + std::to_string(blockShift));
  }
  if (numValues < 0) {
    throw lucene::IllegalArgumentException(
        "numValues can't be negative, got " + std::to_string(numValues));
  }

  // numBlocks = (numValues - 1) >> blockShift + 1, but 0 if numValues == 0
  int64_t numBlocks = numValues == 0 ? 0 : ((numValues - 1) >> blockShift) + 1;
  if (numBlocks > static_cast<int64_t>(std::numeric_limits<int>::max())) {
    throw lucene::IllegalArgumentException(
        "blockShift is too low for the provided number of values: blockShift=" +
        std::to_string(blockShift) + ", numValues=" + std::to_string(numValues));
  }

  int64_t bufferCapacity = std::min(numValues, static_cast<int64_t>(blockSize_));
  buffer_.resize(bufferCapacity);
}

void DirectMonotonicWriter::flush() {
  if (bufferSize_ == 0) {
    return;
  }

  // Compute average increment across the block
  double range = static_cast<double>(buffer_[bufferSize_ - 1] - buffer_[0]);
  double divisor = std::max(1, bufferSize_ - 1);
  float avgInc = static_cast<float>(range / divisor);

  // Subtract expected value (min + avgInc * i) from each element
  for (int i = 0; i < bufferSize_; ++i) {
    int64_t expected = static_cast<int64_t>(avgInc * static_cast<int64_t>(i));
    buffer_[i] -= expected;
  }

  // Find minimum delta
  int64_t min = buffer_[0];
  for (int i = 1; i < bufferSize_; ++i) {
    min = std::min(buffer_[i], min);
  }

  // Compute max delta after shifting by min
  int64_t maxDelta = 0;
  for (int i = 0; i < bufferSize_; ++i) {
    buffer_[i] -= min;
    // Use bitwise OR to handle both positive and negative values
    // (in case of overflow)
    maxDelta |= buffer_[i];
  }

  // Write metadata for this block
  meta_.writeLong(min);
  meta_.writeInt(static_cast<int32_t>(
      *reinterpret_cast<uint32_t*>(&avgInc)));  // Float.floatToIntBits
  meta_.writeLong(data_.getFilePointer() - baseDataPointer_);

  // Write residuals
  if (maxDelta == 0) {
    // All residuals are zero; just write the bits-per-value byte
    meta_.writeByte(static_cast<uint8_t>(0));
  } else {
    // Java's DirectReader supports only specific bpv values
    // {1,2,4,8,12,16,20,24,28,32,40,48,56,64}; round up so cpp-built indexes
    // are readable by Java Lucene. CheckIndex on default-size cpp index
    // exposed bpv=7 segments that Java's DirectReader rejected.
    int bitsRequired =
        DirectWriter::roundBits(DirectWriter::bitsRequired(maxDelta));
    DirectWriter writer(&data_, bufferSize_, bitsRequired);
    for (int i = 0; i < bufferSize_; ++i) {
      writer.add(buffer_[i]);
    }
    writer.finish();
    meta_.writeByte(static_cast<uint8_t>(bitsRequired));
  }

  bufferSize_ = 0;
}

void DirectMonotonicWriter::add(int64_t v) {
  if (v < previous_) {
    throw lucene::IllegalArgumentException(
        "Values do not come in order: " + std::to_string(previous_) + ", " +
        std::to_string(v));
  }

  if (bufferSize_ == static_cast<int>(buffer_.size())) {
    flush();
  }

  buffer_[bufferSize_++] = v;
  previous_ = v;
  count_++;
}

void DirectMonotonicWriter::finish() {
  if (count_ != numValues_) {
    throw lucene::IllegalStateException(
        "Wrong number of values added, expected: " + std::to_string(numValues_) +
        ", got: " + std::to_string(count_));
  }
  if (finished_) {
    throw lucene::IllegalStateException("#finish has been called already");
  }

  if (bufferSize_ > 0) {
    flush();
  }

  finished_ = true;
}

}  // namespace lucene::util::packed
