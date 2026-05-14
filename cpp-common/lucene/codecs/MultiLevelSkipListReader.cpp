// Ported from Lucene 9.7.0 MultiLevelSkipListReader.java (Phase 2 Task 13)

#include "MultiLevelSkipListReader.hpp"

#include <algorithm>
#include <cassert>
#include <climits>
#include <stdexcept>
#include <memory>
#include <utility>

namespace lucene::codecs {

// ---------------------------------------------------------------------------
// MathUtil::log equivalent — 1 + floor(log_base(x))
// ---------------------------------------------------------------------------
int MultiLevelSkipListReader::log(int x, int base) {
  int count = 0;
  while (x >= base) {
    x /= base;
    count++;
  }
  return count;
}

// ---------------------------------------------------------------------------
// Constructors
// ---------------------------------------------------------------------------
MultiLevelSkipListReader::MultiLevelSkipListReader(
    std::shared_ptr<lucene::store::IndexInput> skipStream,
    int maxSkipLevels,
    int skipInterval,
    int skipMultiplier)
    : maxNumberOfSkipLevels_(maxSkipLevels),
      numberOfSkipLevels_(0),
      skipDoc_(maxSkipLevels, 0),
      docCount_(0),
      skipStream_(maxSkipLevels),
      skipPointer_(maxSkipLevels, 0LL),
      skipInterval_(maxSkipLevels),
      numSkipped_(maxSkipLevels, 0),
      childPointer_(maxSkipLevels, 0LL),
      lastDoc_(0),
      lastChildPointer_(0LL),
      skipMultiplier_(skipMultiplier) {
  skipStream_[0] = std::move(skipStream);
  skipInterval_[0] = skipInterval;
  for (int i = 1; i < maxSkipLevels; i++) {
    skipInterval_[i] = skipInterval_[i - 1] * skipMultiplier_;
  }
}

MultiLevelSkipListReader::MultiLevelSkipListReader(
    std::shared_ptr<lucene::store::IndexInput> skipStream,
    int maxSkipLevels,
    int skipInterval)
    : MultiLevelSkipListReader(std::move(skipStream), maxSkipLevels,
                               skipInterval, skipInterval) {}

// ---------------------------------------------------------------------------
// init()
// ---------------------------------------------------------------------------
void MultiLevelSkipListReader::init(int64_t skipPointer, int df) {
  skipPointer_[0] = skipPointer;
  docCount_ = df;

  assert(skipPointer >= 0 && skipPointer <= skipStream_[0]->length());

  std::fill(skipDoc_.begin(), skipDoc_.end(), 0);
  std::fill(numSkipped_.begin(), numSkipped_.end(), 0);
  std::fill(childPointer_.begin(), childPointer_.end(), 0LL);

  // Null out non-base streams from previous usage
  for (int i = 1; i < numberOfSkipLevels_; i++) {
    skipStream_[i] = nullptr;
  }

  loadSkipLevels();
}

// ---------------------------------------------------------------------------
// loadSkipLevels() — reads the level-length table from the base stream
// ---------------------------------------------------------------------------
void MultiLevelSkipListReader::loadSkipLevels() {
  if (docCount_ <= skipInterval_[0]) {
    numberOfSkipLevels_ = 1;
  } else {
    numberOfSkipLevels_ = 1 + log(docCount_ / skipInterval_[0], skipMultiplier_);
  }

  if (numberOfSkipLevels_ > maxNumberOfSkipLevels_) {
    numberOfSkipLevels_ = maxNumberOfSkipLevels_;
  }

  skipStream_[0]->seek(skipPointer_[0]);

  // Read level-length table for levels (numberOfSkipLevels_-1) down to 1.
  // Level 0 comes last (base stream is already positioned past the table).
  for (int i = numberOfSkipLevels_ - 1; i > 0; i--) {
    int64_t length = readLevelLength(*skipStream_[0]);
    skipPointer_[i] = skipStream_[0]->getFilePointer();
    // Clone base stream positioned at start of level i data
    skipStream_[i] = std::static_pointer_cast<lucene::store::IndexInput>(
        skipStream_[0]->clone());
    // Advance base stream past level i data
    skipStream_[0]->seek(skipStream_[0]->getFilePointer() + length);
  }

  // Level 0 data starts where the table ends
  skipPointer_[0] = skipStream_[0]->getFilePointer();
}

// ---------------------------------------------------------------------------
// close()
// ---------------------------------------------------------------------------
void MultiLevelSkipListReader::close() {
  // Skip stream[0] is owned by the caller (Lucene90PostingsReader) — don't close.
  for (int i = 1; i < static_cast<int>(skipStream_.size()); i++) {
    if (skipStream_[i]) {
      skipStream_[i]->close();
      skipStream_[i] = nullptr;
    }
  }
}

// ---------------------------------------------------------------------------
// skipTo()
// ---------------------------------------------------------------------------
int MultiLevelSkipListReader::skipTo(int target) {
  // Walk up to find the highest level that has a skip for this target
  int level = 0;
  while (level < numberOfSkipLevels_ - 1 && target > skipDoc_[level + 1]) {
    level++;
  }

  while (level >= 0) {
    if (target > skipDoc_[level]) {
      if (!loadNextSkip(level)) {
        continue;
      }
    } else {
      // No more skips on this level, step down
      if (level > 0 && lastChildPointer_ > skipStream_[level - 1]->getFilePointer()) {
        seekChild(level - 1);
      }
      level--;
    }
  }

  return numSkipped_[0] - skipInterval_[0] - 1;
}

// ---------------------------------------------------------------------------
// loadNextSkip()
// ---------------------------------------------------------------------------
bool MultiLevelSkipListReader::loadNextSkip(int level) {
  setLastSkipData(level);

  numSkipped_[level] += skipInterval_[level];

  // Compare as unsigned to handle potential overflow
  if (static_cast<unsigned int>(numSkipped_[level]) >
      static_cast<unsigned int>(docCount_)) {
    // Skip list exhausted at this level
    skipDoc_[level] = INT_MAX;
    if (numberOfSkipLevels_ > level) numberOfSkipLevels_ = level;
    return false;
  }

  // Read next skip entry
  skipDoc_[level] += readSkipData(level, *skipStream_[level]);

  if (level != 0) {
    // Read the child pointer (relative to skipPointer_[level-1])
    childPointer_[level] =
        readChildPointer(*skipStream_[level]) + skipPointer_[level - 1];
  }

  return true;
}

// ---------------------------------------------------------------------------
// seekChild()
// ---------------------------------------------------------------------------
void MultiLevelSkipListReader::seekChild(int level) {
  skipStream_[level]->seek(lastChildPointer_);
  numSkipped_[level] = numSkipped_[level + 1] - skipInterval_[level + 1];
  skipDoc_[level] = lastDoc_;
  if (level > 0) {
    childPointer_[level] =
        readChildPointer(*skipStream_[level]) + skipPointer_[level - 1];
  }
}

// ---------------------------------------------------------------------------
// setLastSkipData()
// ---------------------------------------------------------------------------
void MultiLevelSkipListReader::setLastSkipData(int level) {
  lastDoc_ = skipDoc_[level];
  lastChildPointer_ = childPointer_[level];
}

// ---------------------------------------------------------------------------
// readLevelLength() / readChildPointer()
// ---------------------------------------------------------------------------
int64_t MultiLevelSkipListReader::readLevelLength(lucene::store::IndexInput& s) {
  return s.readVLong();
}

int64_t MultiLevelSkipListReader::readChildPointer(lucene::store::IndexInput& s) {
  return s.readVLong();
}

}  // namespace lucene::codecs
