// Ported from Lucene 9.7.0 Lucene90SkipReader.java (Phase 2 Task 13)

#include "Lucene90SkipReader.hpp"
#include "ForUtil.hpp"

#include <algorithm>
#include <cassert>
#include <memory>
#include <utility>

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------
Lucene90SkipReader::Lucene90SkipReader(
    std::shared_ptr<lucene::store::IndexInput> skipStream,
    int maxSkipLevels,
    bool hasPos,
    bool hasOffsets,
    bool hasPayloads)
    : MultiLevelSkipListReader(std::move(skipStream), maxSkipLevels,
                               ForUtil::BLOCK_SIZE, 8),
      docPointer_(maxSkipLevels, 0LL),
      lastDocPointer_(0LL),
      lastPosPointer_(0LL),
      lastPayPointer_(0LL),
      lastPosBufferUpto_(0),
      lastPayloadByteUpto_(0),
      hasPos_(hasPos),
      hasPay_(hasOffsets || hasPayloads),
      hasPayloads_(hasPayloads) {
  if (hasPos_) {
    posPointer_.assign(maxSkipLevels, 0LL);
    posBufferUpto_.assign(maxSkipLevels, 0);
    if (hasPayloads_) {
      payloadByteUpto_.assign(maxSkipLevels, 0);
    }
    if (hasPay_) {
      payPointer_.assign(maxSkipLevels, 0LL);
    }
  }
}

// ---------------------------------------------------------------------------
// trim()
// ---------------------------------------------------------------------------
int Lucene90SkipReader::trim(int df) const {
  return (df % ForUtil::BLOCK_SIZE == 0) ? df - 1 : df;
}

// ---------------------------------------------------------------------------
// init()
// ---------------------------------------------------------------------------
void Lucene90SkipReader::init(int64_t skipPointer,
                              int64_t docBasePointer,
                              int64_t posBasePointer,
                              int64_t payBasePointer,
                              int df) {
  MultiLevelSkipListReader::init(skipPointer, trim(df));

  lastDocPointer_ = docBasePointer;
  lastPosPointer_ = posBasePointer;
  lastPayPointer_  = payBasePointer;

  std::fill(docPointer_.begin(), docPointer_.end(), docBasePointer);

  if (hasPos_) {
    std::fill(posPointer_.begin(), posPointer_.end(), posBasePointer);
    if (hasPay_) {
      std::fill(payPointer_.begin(), payPointer_.end(), payBasePointer);
    }
  } else {
    assert(posBasePointer == 0);
  }
}

// ---------------------------------------------------------------------------
// seekChild()
// ---------------------------------------------------------------------------
void Lucene90SkipReader::seekChild(int level) {
  MultiLevelSkipListReader::seekChild(level);

  docPointer_[level] = lastDocPointer_;
  if (hasPos_) {
    posPointer_[level]     = lastPosPointer_;
    posBufferUpto_[level]  = lastPosBufferUpto_;
    if (!payloadByteUpto_.empty()) {
      payloadByteUpto_[level] = lastPayloadByteUpto_;
    }
    if (hasPay_) {
      payPointer_[level] = lastPayPointer_;
    }
  }
}

// ---------------------------------------------------------------------------
// setLastSkipData()
// ---------------------------------------------------------------------------
void Lucene90SkipReader::setLastSkipData(int level) {
  MultiLevelSkipListReader::setLastSkipData(level);

  lastDocPointer_ = docPointer_[level];
  if (hasPos_) {
    lastPosPointer_    = posPointer_[level];
    lastPosBufferUpto_ = posBufferUpto_[level];
    if (hasPay_) {
      lastPayPointer_ = payPointer_[level];
    }
    if (!payloadByteUpto_.empty()) {
      lastPayloadByteUpto_ = payloadByteUpto_[level];
    }
  }
}

// ---------------------------------------------------------------------------
// readSkipData()
// ---------------------------------------------------------------------------
int Lucene90SkipReader::readSkipData(int level, lucene::store::IndexInput& skipStream) {
  int delta = skipStream.readVInt();
  docPointer_[level] += skipStream.readVLong();

  if (hasPos_) {
    posPointer_[level]    += skipStream.readVLong();
    posBufferUpto_[level]  = skipStream.readVInt();

    if (!payloadByteUpto_.empty()) {
      payloadByteUpto_[level] = skipStream.readVInt();
    }
    if (hasPay_) {
      payPointer_[level] += skipStream.readVLong();
    }
  }

  readImpacts(level, skipStream);
  return delta;
}

// ---------------------------------------------------------------------------
// readImpacts() — default: skip the impacts bytes
// ---------------------------------------------------------------------------
void Lucene90SkipReader::readImpacts(int level, lucene::store::IndexInput& skipStream) {
  (void)level;
  skipStream.skipBytes(static_cast<size_t>(skipStream.readVInt()));
}

}  // namespace lucene::codecs::lucene90
