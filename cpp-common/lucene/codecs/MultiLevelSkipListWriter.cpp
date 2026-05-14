// Ported from Lucene 9.7.0 MultiLevelSkipListWriter.java (Phase 4 Task 5)

#include "MultiLevelSkipListWriter.hpp"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <memory>

#include "../store/IndexOutput.hpp"

namespace lucene::codecs {

// ---------------------------------------------------------------------------
// log — 1 + floor(log_base(x)) — mirrors MathUtil.log(x, base)
// ---------------------------------------------------------------------------
int32_t MultiLevelSkipListWriter::log(int32_t x, int32_t base) {
  int32_t count = 0;
  while (x >= base) {
    x /= base;
    count++;
  }
  return count;
}

// ---------------------------------------------------------------------------
// Constructors
// ---------------------------------------------------------------------------
MultiLevelSkipListWriter::MultiLevelSkipListWriter(int32_t skipInterval,
                                                   int32_t skipMultiplier,
                                                   int32_t maxSkipLevels,
                                                   int32_t df)
    : numberOfSkipLevels_(0),
      skipInterval_(skipInterval),
      skipMultiplier_(skipMultiplier) {
  int32_t levels;
  if (df <= skipInterval) {
    levels = 1;
  } else {
    levels = 1 + log(df / skipInterval, skipMultiplier);
  }
  if (levels > maxSkipLevels) levels = maxSkipLevels;
  numberOfSkipLevels_ = levels;
}

MultiLevelSkipListWriter::MultiLevelSkipListWriter(int32_t skipInterval,
                                                   int32_t maxSkipLevels,
                                                   int32_t df)
    : MultiLevelSkipListWriter(skipInterval, skipInterval, maxSkipLevels, df) {}

// ---------------------------------------------------------------------------
// init()
// ---------------------------------------------------------------------------
void MultiLevelSkipListWriter::init() {
  skipBuffer_.clear();
  skipBuffer_.resize(static_cast<size_t>(numberOfSkipLevels_));
  for (int32_t i = 0; i < numberOfSkipLevels_; ++i) {
    skipBuffer_[i] = std::make_unique<LevelBuffer>();
  }
}

// ---------------------------------------------------------------------------
// resetSkip()
// ---------------------------------------------------------------------------
void MultiLevelSkipListWriter::resetSkip() {
  if (skipBuffer_.empty()) {
    init();
  } else {
    for (auto& buf : skipBuffer_) {
      buf->reset();
    }
  }
}

// ---------------------------------------------------------------------------
// bufferSkip(df)
// ---------------------------------------------------------------------------
void MultiLevelSkipListWriter::bufferSkip(int32_t df) {
  assert(df % skipInterval_ == 0);
  int32_t numLevels = 1;
  int32_t remaining = df / skipInterval_;

  // Determine max level to write
  while ((remaining % skipMultiplier_) == 0 && numLevels < numberOfSkipLevels_) {
    numLevels++;
    remaining /= skipMultiplier_;
  }

  int64_t childPointer = 0;

  for (int32_t level = 0; level < numLevels; ++level) {
    writeSkipData(level, *skipBuffer_[level]);

    int64_t newChildPointer = skipBuffer_[level]->size();

    if (level != 0) {
      // Store child pointer for all levels except the lowest
      writeChildPointer(childPointer, *skipBuffer_[level]);
    }

    childPointer = newChildPointer;
  }
}

// ---------------------------------------------------------------------------
// writeSkip(output) → skipPointer
// ---------------------------------------------------------------------------
int64_t MultiLevelSkipListWriter::writeSkip(lucene::store::IndexOutput& output) {
  int64_t skipPointer = output.getFilePointer();

  if (skipBuffer_.empty()) return skipPointer;

  for (int32_t level = numberOfSkipLevels_ - 1; level > 0; --level) {
    int64_t length = skipBuffer_[level]->size();
    if (length > 0) {
      writeLevelLength(length, output);
      skipBuffer_[level]->copyTo(output);
    }
  }
  skipBuffer_[0]->copyTo(output);

  return skipPointer;
}

// ---------------------------------------------------------------------------
// writeLevelLength() / writeChildPointer()
// ---------------------------------------------------------------------------
void MultiLevelSkipListWriter::writeLevelLength(int64_t levelLength,
                                                 lucene::store::IndexOutput& output) {
  output.writeVLong(levelLength);
}

void MultiLevelSkipListWriter::writeChildPointer(int64_t childPointer,
                                                  lucene::store::DataOutput& skipBuffer) {
  skipBuffer.writeVLong(childPointer);
}

}  // namespace lucene::codecs
