// Ported from Lucene 9.7.0 Lucene90SkipWriter.java (Phase 4 Task 5)

#include "Lucene90SkipWriter.hpp"

#include <algorithm>
#include <cassert>

#include "../../store/DataOutput.hpp"
#include "../../store/IndexOutput.hpp"
#include "ForUtil.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------
Lucene90SkipWriter::Lucene90SkipWriter(int32_t maxSkipLevels,
                                       int32_t blockSize,
                                       int32_t docCount,
                                       lucene::store::IndexOutput* docOut,
                                       lucene::store::IndexOutput* posOut,
                                       lucene::store::IndexOutput* payOut)
    : MultiLevelSkipListWriter(blockSize, 8, maxSkipLevels, docCount),
      lastSkipDoc_(maxSkipLevels, 0),
      lastSkipDocPointer_(maxSkipLevels, 0LL),
      docOut_(docOut),
      posOut_(posOut),
      payOut_(payOut),
      curDoc_(0),
      curDocPointer_(0LL),
      curPosPointer_(0LL),
      curPayPointer_(0LL),
      curPosBufferUpto_(0),
      curPayloadByteUpto_(0),
      fieldHasPositions_(false),
      fieldHasOffsets_(false),
      fieldHasPayloads_(false),
      initialized_(false),
      lastDocFP_(0LL),
      lastPosFP_(0LL),
      lastPayFP_(0LL) {
  if (posOut_ != nullptr) {
    lastSkipPosPointer_.assign(maxSkipLevels, 0LL);
    if (payOut_ != nullptr) {
      lastSkipPayPointer_.assign(maxSkipLevels, 0LL);
    }
    lastPayloadByteUpto_.assign(maxSkipLevels, 0);
  }
}

// ---------------------------------------------------------------------------
// setField()
// ---------------------------------------------------------------------------
void Lucene90SkipWriter::setField(bool fieldHasPositions,
                                   bool fieldHasOffsets,
                                   bool fieldHasPayloads) {
  fieldHasPositions_ = fieldHasPositions;
  fieldHasOffsets_   = fieldHasOffsets;
  fieldHasPayloads_  = fieldHasPayloads;
}

// ---------------------------------------------------------------------------
// resetSkip() — save file-pointer snapshots; defer buffer reset to initSkip()
// ---------------------------------------------------------------------------
void Lucene90SkipWriter::resetSkip() {
  lastDocFP_ = docOut_->getFilePointer();
  if (fieldHasPositions_) {
    lastPosFP_ = posOut_->getFilePointer();
    if (fieldHasOffsets_ || fieldHasPayloads_) {
      lastPayFP_ = payOut_->getFilePointer();
    }
  }
  initialized_ = false;
}

// ---------------------------------------------------------------------------
// initSkip() — called on first bufferSkip() for each term
// ---------------------------------------------------------------------------
void Lucene90SkipWriter::initSkip() {
  if (!initialized_) {
    // Reset the per-level in-memory buffers via base-class resetSkip()
    MultiLevelSkipListWriter::resetSkip();

    std::fill(lastSkipDoc_.begin(), lastSkipDoc_.end(), 0);
    std::fill(lastSkipDocPointer_.begin(), lastSkipDocPointer_.end(), lastDocFP_);

    if (fieldHasPositions_) {
      std::fill(lastSkipPosPointer_.begin(), lastSkipPosPointer_.end(), lastPosFP_);
      if (!lastPayloadByteUpto_.empty()) {
        std::fill(lastPayloadByteUpto_.begin(), lastPayloadByteUpto_.end(), 0);
      }
      if (fieldHasOffsets_ || fieldHasPayloads_) {
        std::fill(lastSkipPayPointer_.begin(), lastSkipPayPointer_.end(), lastPayFP_);
      }
    }

    initialized_ = true;
  }
}

// ---------------------------------------------------------------------------
// bufferSkip()
// ---------------------------------------------------------------------------
void Lucene90SkipWriter::bufferSkip(int32_t doc,
                                     int32_t numDocs,
                                     int64_t /*docFP*/,
                                     int64_t posFP,
                                     int32_t posBufferUpto,
                                     int32_t payloadByteUpto,
                                     int64_t payFP) {
  initSkip();

  curDoc_            = doc;
  curDocPointer_     = docOut_->getFilePointer();
  curPosPointer_     = posFP;
  curPayPointer_     = payFP;
  curPosBufferUpto_  = posBufferUpto;
  curPayloadByteUpto_ = payloadByteUpto;

  MultiLevelSkipListWriter::bufferSkip(numDocs);
}

// ---------------------------------------------------------------------------
// writeSkipData() — called by MultiLevelSkipListWriter::bufferSkip() per level
// ---------------------------------------------------------------------------
void Lucene90SkipWriter::writeSkipData(int32_t level,
                                        lucene::store::DataOutput& skipBuffer) {
  int32_t delta = curDoc_ - lastSkipDoc_[level];
  skipBuffer.writeVInt(delta);
  lastSkipDoc_[level] = curDoc_;

  skipBuffer.writeVLong(curDocPointer_ - lastSkipDocPointer_[level]);
  lastSkipDocPointer_[level] = curDocPointer_;

  if (fieldHasPositions_) {
    skipBuffer.writeVLong(curPosPointer_ - lastSkipPosPointer_[level]);
    lastSkipPosPointer_[level] = curPosPointer_;

    skipBuffer.writeVInt(curPosBufferUpto_);

    if (fieldHasPayloads_) {
      skipBuffer.writeVInt(curPayloadByteUpto_);
    }

    if (fieldHasOffsets_ || fieldHasPayloads_) {
      skipBuffer.writeVLong(curPayPointer_ - lastSkipPayPointer_[level]);
      lastSkipPayPointer_[level] = curPayPointer_;
    }
  }

  // Impacts: write vint(0) for empty impacts blob.
  // The reader always consumes: vint(len) then len bytes.
  skipBuffer.writeVInt(0);
}

// ---------------------------------------------------------------------------
// writeSkip() — delegates to base class
// ---------------------------------------------------------------------------
int64_t Lucene90SkipWriter::writeSkip(lucene::store::IndexOutput& output) {
  return MultiLevelSkipListWriter::writeSkip(output);
}

}  // namespace lucene::codecs::lucene90
