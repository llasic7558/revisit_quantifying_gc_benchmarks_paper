// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Phase 2 Task 18.

#include "SegmentTermsEnumFrame.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>

#include "BlockTreeTermsReader.hpp"
#include "FieldReader.hpp"
#include "SegmentTermsEnum.hpp"
#include "../../CorruptIndexException.hpp"
#include "../../index/IndexOptions.hpp"

namespace {

/**
 * Compare two byte ranges unsigned-lexicographically.
 * Returns <0, 0, or >0 (like C strcmp semantics).
 */
static int compareUnsigned(const uint8_t* a, int aLen,
                            const uint8_t* b, int bLen) {
  const int minLen = std::min(aLen, bLen);
  for (int i = 0; i < minLen; ++i) {
    const int diff = (a[i] & 0xFF) - (b[i] & 0xFF);
    if (diff != 0) return diff;
  }
  return aLen - bLen;
}

}  // namespace

namespace lucene::codecs::blocktree {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

SegmentTermsEnumFrame::SegmentTermsEnumFrame(SegmentTermsEnum* ste, int ord)
    : ord(ord),
      ste_(ste) {
  // Allocate initial buffers
  suffixBytes.resize(128);
  suffixLengthBytes.resize(32);
  statBytes.resize(64);
  floorData.resize(32);
  bytes.resize(32);

  // newTermState() — delegate to the postings reader
  state = ste_->fr->parent_->postingsReader_->newTermState();
  state->totalTermFreq = -1;
}

// ---------------------------------------------------------------------------
// Floor data
// ---------------------------------------------------------------------------

void SegmentTermsEnumFrame::setFloorData(lucene::store::ByteArrayDataInput& in,
                                          const lucene::BytesRef& source) {
  // Java: int numBytes = source.length - (in.getPosition() - source.offset)
  const int numBytes = source.length - (in.getPosition() - source.offset);
  if (static_cast<int>(floorData.size()) < numBytes) {
    // Oversize: grow by ~50%
    floorData.resize(static_cast<size_t>(numBytes + numBytes / 2 + 16));
  }
  std::memcpy(floorData.data(),
              source.bytes.data() + source.offset + in.getPosition(),
              static_cast<size_t>(numBytes));
  floorDataReader.reset(floorData.data(), 0, numBytes);
  numFollowFloorBlocks = floorDataReader.readVInt();
  nextFloorLabel = floorDataReader.readByte() & 0xFF;
}

// ---------------------------------------------------------------------------
// Block state helpers
// ---------------------------------------------------------------------------

int SegmentTermsEnumFrame::getTermBlockOrd() const {
  return isLeafBlock ? nextEnt : state->termBlockOrd;
}

void SegmentTermsEnumFrame::loadNextFloorBlock() {
  assert(hasArc == false || isFloor);
  fp = fpEnd;
  nextEnt = -1;
  loadBlock();
}

void SegmentTermsEnumFrame::loadBlock() {
  // Lazy-clone termsIn on first use
  ste_->initIndexInput();

  if (nextEnt != -1) {
    // Already loaded
    return;
  }

  ste_->in_->seek(fp);
  int code = ste_->in_->readVInt();
  entCount = code >> 1;
  assert(entCount > 0);
  isLastInFloor = (code & 1) != 0;

  const int64_t startSuffixFP = ste_->in_->getFilePointer();

  // term suffixes
  const int64_t codeL = ste_->in_->readVLong();
  isLeafBlock = (codeL & 0x04) != 0;
  const int numSuffixBytes = static_cast<int>(codeL >> 3);
  if (static_cast<int>(suffixBytes.size()) < numSuffixBytes) {
    suffixBytes.resize(static_cast<size_t>(numSuffixBytes + numSuffixBytes / 2 + 16));
  }
  try {
    compressionAlg = compressionAlgorithmByCode(static_cast<int>(codeL & 0x03));
  } catch (const std::invalid_argument& e) {
    throw lucene::CorruptIndexException(e.what());
  }
  compressionAlgorithmRead(compressionAlg, *ste_->in_, suffixBytes.data(), numSuffixBytes);
  suffixesReader.reset(suffixBytes.data(), 0, numSuffixBytes);

  // suffix length bytes
  int numSuffixLengthBytes = ste_->in_->readVInt();
  const bool allEqual = (numSuffixLengthBytes & 0x01) != 0;
  numSuffixLengthBytes >>= 1;
  if (static_cast<int>(suffixLengthBytes.size()) < numSuffixLengthBytes) {
    suffixLengthBytes.resize(static_cast<size_t>(numSuffixLengthBytes + numSuffixLengthBytes / 2 + 16));
  }
  if (allEqual) {
    const uint8_t b = ste_->in_->readByte();
    std::fill(suffixLengthBytes.begin(),
              suffixLengthBytes.begin() + numSuffixLengthBytes, b);
  } else {
    ste_->in_->readBytes(suffixLengthBytes.data(),
                         static_cast<size_t>(numSuffixLengthBytes));
  }
  suffixLengthsReader.reset(suffixLengthBytes.data(), 0, numSuffixLengthBytes);
  totalSuffixBytes = ste_->in_->getFilePointer() - startSuffixFP;

  // stats
  int numBytes2 = ste_->in_->readVInt();
  if (static_cast<int>(statBytes.size()) < numBytes2) {
    statBytes.resize(static_cast<size_t>(numBytes2 + numBytes2 / 2 + 16));
  }
  ste_->in_->readBytes(statBytes.data(), static_cast<size_t>(numBytes2));
  statsReader.reset(statBytes.data(), 0, numBytes2);
  statsSingletonRunLength = 0;
  metaDataUpto = 0;

  state->termBlockOrd = 0;
  nextEnt = 0;
  lastSubFP = -1;

  // metadata
  int numBytes3 = ste_->in_->readVInt();
  if (static_cast<int>(bytes.size()) < numBytes3) {
    bytes.resize(static_cast<size_t>(numBytes3 + numBytes3 / 2 + 16));
  }
  ste_->in_->readBytes(bytes.data(), static_cast<size_t>(numBytes3));
  bytesReader.reset(bytes.data(), 0, numBytes3);

  fpEnd = ste_->in_->getFilePointer();
}

void SegmentTermsEnumFrame::rewind() {
  fp = fpOrig;
  nextEnt = -1;
  hasTerms = hasTermsOrig;
  if (isFloor) {
    floorDataReader.rewind();
    numFollowFloorBlocks = floorDataReader.readVInt();
    assert(numFollowFloorBlocks > 0);
    nextFloorLabel = floorDataReader.readByte() & 0xFF;
  }
}

// ---------------------------------------------------------------------------
// Entry iteration
// ---------------------------------------------------------------------------

bool SegmentTermsEnumFrame::next() {
  if (isLeafBlock) {
    nextLeaf();
    return false;
  } else {
    return nextNonLeaf();
  }
}

void SegmentTermsEnumFrame::nextLeaf() {
  assert(nextEnt != -1 && nextEnt < entCount);
  ++nextEnt;
  suffix = suffixLengthsReader.readVInt();
  startBytePos = suffixesReader.getPosition();
  ste_->termSetLength(prefix + suffix);
  ste_->termGrow(prefix + suffix);
  suffixesReader.readBytes(ste_->termBytes_.data() + prefix,
                           static_cast<size_t>(suffix));
  ste_->termExists = true;
}

bool SegmentTermsEnumFrame::nextNonLeaf() {
  while (true) {
    if (nextEnt == entCount) {
      assert(hasArc == false || (isFloor && !isLastInFloor));
      loadNextFloorBlock();
      if (isLeafBlock) {
        nextLeaf();
        return false;
      } else {
        continue;
      }
    }

    assert(nextEnt != -1 && nextEnt < entCount);
    ++nextEnt;
    const int code = suffixLengthsReader.readVInt();
    suffix = code >> 1;
    startBytePos = suffixesReader.getPosition();
    ste_->termSetLength(prefix + suffix);
    ste_->termGrow(prefix + suffix);
    suffixesReader.readBytes(ste_->termBytes_.data() + prefix,
                             static_cast<size_t>(suffix));
    if ((code & 1) == 0) {
      // A normal term
      ste_->termExists = true;
      subCode = 0;
      state->termBlockOrd++;
      return false;
    } else {
      // A sub-block; make sub-FP absolute
      ste_->termExists = false;
      subCode = suffixLengthsReader.readVLong();
      lastSubFP = fp - subCode;
      return true;
    }
  }
}

// ---------------------------------------------------------------------------
// Floor navigation
// ---------------------------------------------------------------------------

void SegmentTermsEnumFrame::scanToFloorFrame(const lucene::BytesRef& target) {
  if (!isFloor || target.length <= prefix) {
    return;
  }

  const int targetLabel = target.bytes[target.offset + prefix] & 0xFF;

  if (targetLabel < nextFloorLabel) {
    return;
  }

  assert(numFollowFloorBlocks != 0);

  int64_t newFP = fpOrig;
  while (true) {
    const int64_t code2 = floorDataReader.readVLong();
    newFP = fpOrig + (code2 >> 1);
    hasTerms = (code2 & 1) != 0;

    isLastInFloor = (numFollowFloorBlocks == 1);
    --numFollowFloorBlocks;

    if (isLastInFloor) {
      nextFloorLabel = 256;
      break;
    } else {
      nextFloorLabel = floorDataReader.readByte() & 0xFF;
      if (targetLabel < nextFloorLabel) {
        break;
      }
    }
  }

  if (newFP != fp) {
    nextEnt = -1;
    fp = newFP;
  }
}

// ---------------------------------------------------------------------------
// Metadata decode
// ---------------------------------------------------------------------------

void SegmentTermsEnumFrame::decodeMetaData() {
  const int limit = getTermBlockOrd();
  bool absolute = (metaDataUpto == 0);
  assert(limit > 0);

  while (metaDataUpto < limit) {
    if (statsSingletonRunLength > 0) {
      state->docFreq = 1;
      state->totalTermFreq = 1;
      --statsSingletonRunLength;
    } else {
      int token = statsReader.readVInt();
      if ((token & 1) == 1) {
        state->docFreq = 1;
        state->totalTermFreq = 1;
        statsSingletonRunLength = token >> 1;
      } else {
        state->docFreq = token >> 1;
        if (ste_->fr->fieldInfo_.getIndexOptions() == lucene::index::IndexOptions::DOCS) {
          state->totalTermFreq = state->docFreq;
        } else {
          state->totalTermFreq = state->docFreq + statsReader.readVLong();
        }
      }
    }

    // Decode per-term postings metadata
    ste_->fr->parent_->postingsReader_->decodeTerm(
        bytesReader, ste_->fr->fieldInfo_, *state, absolute);

    ++metaDataUpto;
    absolute = false;
  }
  state->termBlockOrd = metaDataUpto;
}

// ---------------------------------------------------------------------------
// Sub-block scan
// ---------------------------------------------------------------------------

void SegmentTermsEnumFrame::scanToSubBlock(int64_t subFP) {
  assert(!isLeafBlock);
  if (lastSubFP == subFP) {
    return;
  }
  assert(subFP < fp);
  const int64_t targetSubCode = fp - subFP;
  while (true) {
    assert(nextEnt < entCount);
    ++nextEnt;
    const int code = suffixLengthsReader.readVInt();
    suffixesReader.skipBytes(static_cast<size_t>(code >> 1));
    if ((code & 1) != 0) {
      const int64_t sc = suffixLengthsReader.readVLong();
      if (targetSubCode == sc) {
        lastSubFP = subFP;
        return;
      }
    } else {
      state->termBlockOrd++;
    }
  }
}

// ---------------------------------------------------------------------------
// Term scan
// ---------------------------------------------------------------------------

lucene::index::SeekStatus SegmentTermsEnumFrame::scanToTerm(
    const lucene::BytesRef& target, bool exactOnly) {
  return isLeafBlock
      ? scanToTermLeaf(target, exactOnly)
      : scanToTermNonLeaf(target, exactOnly);
}

lucene::index::SeekStatus SegmentTermsEnumFrame::scanToTermLeaf(
    const lucene::BytesRef& target, bool exactOnly) {
  assert(nextEnt != -1);

  ste_->termExists = true;
  subCode = 0;

  if (nextEnt == entCount) {
    if (exactOnly) {
      fillTerm();
    }
    return lucene::index::SeekStatus::END;
  }

  assert(prefixMatches(target));

  do {
    ++nextEnt;
    suffix = suffixLengthsReader.readVInt();
    startBytePos = suffixesReader.getPosition();
    suffixesReader.skipBytes(static_cast<size_t>(suffix));

    const int cmp = compareUnsigned(
        suffixBytes.data() + startBytePos, suffix,
        target.bytes.data() + target.offset + prefix, target.length - prefix);

    if (cmp < 0) {
      // still before target
    } else if (cmp > 0) {
      fillTerm();
      return lucene::index::SeekStatus::NOT_FOUND;
    } else {
      // exact match
      assert(ste_->termExists);
      fillTerm();
      return lucene::index::SeekStatus::FOUND;
    }
  } while (nextEnt < entCount);

  if (exactOnly) {
    fillTerm();
  }
  return lucene::index::SeekStatus::END;
}

lucene::index::SeekStatus SegmentTermsEnumFrame::scanToTermNonLeaf(
    const lucene::BytesRef& target, bool exactOnly) {
  assert(nextEnt != -1);

  if (nextEnt == entCount) {
    if (exactOnly) {
      fillTerm();
      ste_->termExists = (subCode == 0);
    }
    return lucene::index::SeekStatus::END;
  }

  assert(prefixMatches(target));

  while (nextEnt < entCount) {
    ++nextEnt;
    const int code = suffixLengthsReader.readVInt();
    suffix = code >> 1;

    const int termLen = prefix + suffix;
    startBytePos = suffixesReader.getPosition();
    suffixesReader.skipBytes(static_cast<size_t>(suffix));
    ste_->termExists = (code & 1) == 0;
    if (ste_->termExists) {
      state->termBlockOrd++;
      subCode = 0;
    } else {
      subCode = suffixLengthsReader.readVLong();
      lastSubFP = fp - subCode;
    }

    const int cmp = compareUnsigned(
        suffixBytes.data() + startBytePos, suffix,
        target.bytes.data() + target.offset + prefix, target.length - prefix);

    if (cmp < 0) {
      // still before target
    } else if (cmp > 0) {
      fillTerm();

      if (!exactOnly && !ste_->termExists) {
        // We are on a sub-block; push into it and find first term
        ste_->currentFrame = ste_->pushFrame(nullptr, ste_->currentFrame->lastSubFP, termLen);
        ste_->currentFrame->loadBlock();
        while (ste_->currentFrame->next()) {
          ste_->currentFrame = ste_->pushFrame(nullptr, ste_->currentFrame->lastSubFP,
                                                ste_->termLength_);
          ste_->currentFrame->loadBlock();
        }
      }
      return lucene::index::SeekStatus::NOT_FOUND;
    } else {
      // exact match
      assert(ste_->termExists);
      fillTerm();
      return lucene::index::SeekStatus::FOUND;
    }
  }

  if (exactOnly) {
    fillTerm();
  }
  return lucene::index::SeekStatus::END;
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

void SegmentTermsEnumFrame::fillTerm() {
  const int termLength = prefix + suffix;
  ste_->termSetLength(termLength);
  ste_->termGrow(termLength);
  std::memcpy(ste_->termBytes_.data() + prefix,
              suffixBytes.data() + startBytePos,
              static_cast<size_t>(suffix));
}

bool SegmentTermsEnumFrame::prefixMatches(const lucene::BytesRef& target) const {
  for (int bytePos = 0; bytePos < prefix; ++bytePos) {
    if ((target.bytes[target.offset + bytePos] & 0xFF) !=
        (ste_->termBytes_[bytePos] & 0xFF)) {
      return false;
    }
  }
  return true;
}

}  // namespace lucene::codecs::blocktree
