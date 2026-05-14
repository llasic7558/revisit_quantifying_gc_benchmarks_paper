// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FST.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// READ-SIDE ONLY.  Writer-side code (addNode, finish, save, etc.) deferred to Phase 4.

#include "FST.hpp"
#include "BitTableUtil.hpp"
#include "OnHeapFSTStore.hpp"
#include "../../codecs/CodecUtil.hpp"
#include "../../IOException.hpp"

#include <cassert>
#include <stdexcept>
#include <string>
#include <algorithm>
#include <memory>
#include <utility>

namespace lucene::util::fst {

// ---------------------------------------------------------------------------
// Constructor helpers
// ---------------------------------------------------------------------------

static constexpr int DEFAULT_MAX_BLOCK_BITS = 30;  // up to 1 GB in one BytesStore

FST::FST(lucene::store::DataInput& metaIn,
         lucene::store::DataInput& in,
         std::shared_ptr<Outputs> outputs)
    : FST(metaIn, in, std::move(outputs),
          std::make_unique<OnHeapFSTStore>(DEFAULT_MAX_BLOCK_BITS)) {}

FST::FST(lucene::store::DataInput& metaIn,
         lucene::store::DataInput& in,
         std::shared_ptr<Outputs> outputs,
         std::unique_ptr<FSTStore> fstStore)
    : outputs_(std::move(outputs)), fstStore_(std::move(fstStore)) {

  // Read and validate header.
  version_ = lucene::codecs::CodecUtil::checkHeader(
      metaIn, "FST", VERSION_START, VERSION_CURRENT);

  // Empty-string output.
  uint8_t hasEmptyOutput = metaIn.readByte();
  if (hasEmptyOutput == 1) {
    // 1 KB blocks for the small scratch store.
    BytesStore emptyBytes(10);
    int32_t numBytes = metaIn.readVInt();
    emptyBytes.copyBytes(metaIn, static_cast<int64_t>(numBytes));

    // De-serialize via reverse reader.
    auto reader = emptyBytes.getReverseReader();
    if (numBytes > 0) {
      reader->setPosition(static_cast<int64_t>(numBytes) - 1);
    }
    emptyOutput_ = outputs_->readFinalOutput(*reader);
  }

  // Input type.
  uint8_t t = metaIn.readByte();
  switch (t) {
    case 0: inputType_ = InputType::BYTE1; break;
    case 1: inputType_ = InputType::BYTE2; break;
    case 2: inputType_ = InputType::BYTE4; break;
    default:
      throw lucene::IOException("invalid FST inputType byte: " + std::to_string(t));
  }

  startNode_ = metaIn.readVLong();

  int64_t numBytes = metaIn.readVLong();
  fstStore_->init(in, numBytes);
}

// ---------------------------------------------------------------------------
// Read API
// ---------------------------------------------------------------------------

int FST::readLabel(lucene::store::DataInput& in) {
  int v;
  if (inputType_ == InputType::BYTE1) {
    v = in.readByte() & 0xFF;
  } else if (inputType_ == InputType::BYTE2) {
    if (version_ < VERSION_LITTLE_ENDIAN) {
      // Big-endian short (pre-v8)
      int16_t s = in.readShort();
      // reverse bytes
      v = (static_cast<uint16_t>(s) >> 8) | ((s & 0xFF) << 8);
      v &= 0xFFFF;
    } else {
      v = in.readShort() & 0xFFFF;
    }
  } else {
    v = in.readVInt();
  }
  return v;
}

FST::Arc& FST::getFirstArc(Arc& arc) {
  const BytesRef& NO_OUTPUT = outputs_->getNoOutput();

  if (emptyOutput_.has_value()) {
    arc.flags = static_cast<int8_t>(BIT_FINAL_ARC | BIT_LAST_ARC);
    arc.nextFinalOutput = *emptyOutput_;
    if (arc.nextFinalOutput.length > 0) {
      // emptyOutput != NO_OUTPUT
      arc.flags = static_cast<int8_t>(arc.flags | BIT_ARC_HAS_FINAL_OUTPUT);
    }
  } else {
    arc.flags = static_cast<int8_t>(BIT_LAST_ARC);
    arc.nextFinalOutput = NO_OUTPUT;
  }
  arc.output = NO_OUTPUT;
  arc.target = startNode_;
  return arc;
}

void FST::readPresenceBytes(Arc& arc, BytesReader& in) {
  assert(arc.bytesPerArc > 0);
  assert(arc.nodeFlags == ARCS_FOR_DIRECT_ADDRESSING);
  arc.bitTableStart = in.getPosition();
  in.skipBytes(static_cast<size_t>(getNumPresenceBytes(arc.numArcs)));
}

FST::Arc& FST::readFirstTargetArc(const Arc& follow, Arc& arc, BytesReader& in) {
  if (follow.isFinal()) {
    // Insert fake final first arc.
    arc.label  = END_LABEL;
    arc.output = follow.nextFinalOutput;
    arc.flags  = static_cast<int8_t>(BIT_FINAL_ARC);
    if (follow.target <= 0) {
      arc.flags |= static_cast<int8_t>(BIT_LAST_ARC);
    } else {
      // NOTE: nextArc is a node (not an address) in this case.
      arc.nextArc = follow.target;
    }
    arc.target    = FINAL_END_NODE;
    arc.nodeFlags = arc.flags;
    return arc;
  } else {
    return readFirstRealTargetArc(follow.target, arc, in);
  }
}

FST::Arc& FST::readFirstRealTargetArc(int64_t nodeAddress, Arc& arc, BytesReader& in) {
  in.setPosition(nodeAddress);

  int8_t nodeFlags = arc.nodeFlags = in.readByte();
  if (nodeFlags == ARCS_FOR_BINARY_SEARCH || nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
    arc.numArcs    = in.readVInt();
    arc.bytesPerArc = in.readVInt();
    arc.arcIdx     = -1;
    if (nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
      readPresenceBytes(arc, in);
      arc.firstLabel    = readLabel(in);
      arc.presenceIndex = -1;
    }
    arc.posArcsStart = in.getPosition();
  } else {
    arc.nextArc     = nodeAddress;
    arc.bytesPerArc = 0;
  }

  return readNextRealArc(arc, in);
}

FST::Arc& FST::readNextArc(Arc& arc, BytesReader& in) {
  if (arc.label == END_LABEL) {
    // This was a fake inserted "final" arc.
    if (arc.nextArc <= 0) {
      throw lucene::IllegalArgumentException("cannot readNextArc when arc.isLast()=true");
    }
    return readFirstRealTargetArc(arc.nextArc, arc, in);
  } else {
    return readNextRealArc(arc, in);
  }
}

FST::Arc& FST::readNextRealArc(Arc& arc, BytesReader& in) {
  if (arc.nodeFlags == ARCS_FOR_BINARY_SEARCH) {
    assert(arc.bytesPerArc > 0);
    ++arc.arcIdx;
    assert(arc.arcIdx >= 0 && arc.arcIdx < arc.numArcs);
    in.setPosition(arc.posArcsStart - arc.arcIdx * static_cast<int64_t>(arc.bytesPerArc));
    arc.flags = in.readByte();
  } else if (arc.nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
    assert(arc.bytesPerArc > 0);
    // Find the next set bit in the bit-table after the current arcIdx.
    in.setPosition(arc.bitTableStart);
    int nextIndex = BitTableUtil::nextBitSet(arc.arcIdx, getNumPresenceBytes(arc.numArcs), in);
    return readArcByDirectAddressing(arc, in, nextIndex, arc.presenceIndex + 1);
  } else {
    // Variable-length arcs — linear scan.
    assert(arc.bytesPerArc == 0);
    in.setPosition(arc.nextArc);
    arc.flags = in.readByte();
  }
  return readArc(arc, in);
}

FST::Arc& FST::readArc(Arc& arc, BytesReader& in) {
  if (arc.nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
    arc.label = arc.firstLabel + arc.arcIdx;
  } else {
    arc.label = readLabel(in);
  }

  if (arc.flag(BIT_ARC_HAS_OUTPUT)) {
    arc.output = outputs_->read(in);
  } else {
    arc.output = outputs_->getNoOutput();
  }

  if (arc.flag(BIT_ARC_HAS_FINAL_OUTPUT)) {
    arc.nextFinalOutput = outputs_->readFinalOutput(in);
  } else {
    arc.nextFinalOutput = outputs_->getNoOutput();
  }

  if (arc.flag(BIT_STOP_NODE)) {
    if (arc.flag(BIT_FINAL_ARC)) {
      arc.target = FINAL_END_NODE;
    } else {
      arc.target = NON_FINAL_END_NODE;
    }
    arc.nextArc = in.getPosition();
  } else if (arc.flag(BIT_TARGET_NEXT)) {
    arc.nextArc = in.getPosition();
    if (!arc.flag(BIT_LAST_ARC)) {
      if (arc.bytesPerArc == 0) {
        seekToNextNode(in);
      } else {
        int numArcs;
        if (arc.nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
          in.setPosition(arc.bitTableStart);
          numArcs = BitTableUtil::countBits(getNumPresenceBytes(arc.numArcs), in);
        } else {
          numArcs = arc.numArcs;
        }
        in.setPosition(arc.posArcsStart - arc.bytesPerArc * static_cast<int64_t>(numArcs));
      }
    }
    arc.target = in.getPosition();
  } else {
    arc.target  = readUnpackedNodeTarget(in);
    arc.nextArc = in.getPosition();
  }
  return arc;
}

int64_t FST::readUnpackedNodeTarget(BytesReader& in) {
  return in.readVLong();
}

void FST::seekToNextNode(BytesReader& in) {
  while (true) {
    int flags = in.readByte();
    readLabel(in);

    if (flag(flags, BIT_ARC_HAS_OUTPUT)) {
      outputs_->skipOutput(in);
    }
    if (flag(flags, BIT_ARC_HAS_FINAL_OUTPUT)) {
      outputs_->skipFinalOutput(in);
    }
    if (!flag(flags, BIT_STOP_NODE) && !flag(flags, BIT_TARGET_NEXT)) {
      readUnpackedNodeTarget(in);
    }
    if (flag(flags, BIT_LAST_ARC)) {
      return;
    }
  }
}

FST::Arc& FST::readArcByIndex(Arc& arc, BytesReader& in, int idx) {
  assert(arc.bytesPerArc > 0);
  assert(arc.nodeFlags == ARCS_FOR_BINARY_SEARCH);
  assert(idx >= 0 && idx < arc.numArcs);
  in.setPosition(arc.posArcsStart - idx * static_cast<int64_t>(arc.bytesPerArc));
  arc.arcIdx = idx;
  arc.flags  = in.readByte();
  return readArc(arc, in);
}

FST::Arc& FST::readArcByDirectAddressing(Arc& arc, BytesReader& in, int rangeIndex) {
  // Count presence bits up to rangeIndex to find the actual arc offset.
  in.setPosition(arc.bitTableStart);
  int pIdx = BitTableUtil::countBitsUpTo(rangeIndex, in);
  return readArcByDirectAddressing(arc, in, rangeIndex, pIdx);
}

FST::Arc& FST::readArcByDirectAddressing(Arc& arc, BytesReader& in, int rangeIndex, int presenceIndex) {
  in.setPosition(arc.posArcsStart - presenceIndex * static_cast<int64_t>(arc.bytesPerArc));
  arc.arcIdx        = rangeIndex;
  arc.presenceIndex = presenceIndex;
  arc.flags         = in.readByte();
  return readArc(arc, in);
}

FST::Arc& FST::readLastArcByDirectAddressing(Arc& arc, BytesReader& in) {
  in.setPosition(arc.bitTableStart);
  int pIdx = BitTableUtil::countBits(getNumPresenceBytes(arc.numArcs), in) - 1;
  return readArcByDirectAddressing(arc, in, arc.numArcs - 1, pIdx);
}

FST::Arc& FST::readLastTargetArc(const Arc& follow, Arc& arc, BytesReader& in) {
  if (!targetHasArcs(follow)) {
    assert(follow.isFinal());
    arc.label    = END_LABEL;
    arc.target   = FINAL_END_NODE;
    arc.output   = follow.nextFinalOutput;
    arc.flags    = static_cast<int8_t>(BIT_LAST_ARC);
    arc.nodeFlags = arc.flags;
    return arc;
  } else {
    in.setPosition(follow.target);
    int8_t nodeFlags = arc.nodeFlags = in.readByte();
    if (nodeFlags == ARCS_FOR_BINARY_SEARCH || nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
      arc.numArcs     = in.readVInt();
      arc.bytesPerArc = in.readVInt();
      if (nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
        readPresenceBytes(arc, in);
        arc.firstLabel   = readLabel(in);
        arc.posArcsStart = in.getPosition();
        readLastArcByDirectAddressing(arc, in);
      } else {
        arc.arcIdx       = arc.numArcs - 2;
        arc.posArcsStart = in.getPosition();
        readNextRealArc(arc, in);
      }
    } else {
      arc.flags       = nodeFlags;
      arc.bytesPerArc = 0;
      while (!arc.isLast()) {
        readLabel(in);
        if (arc.flag(BIT_ARC_HAS_OUTPUT)) {
          outputs_->skipOutput(in);
        }
        if (arc.flag(BIT_ARC_HAS_FINAL_OUTPUT)) {
          outputs_->skipFinalOutput(in);
        }
        if (!arc.flag(BIT_STOP_NODE) && !arc.flag(BIT_TARGET_NEXT)) {
          readUnpackedNodeTarget(in);
        }
        arc.flags = in.readByte();
      }
      // Java: in.skipBytes(-1) — undo the last-flags read so readNextRealArc re-reads it.
      // For the reverse reader, reading decreases position, so un-reading adds 1.
      // setPosition(pos + 1) is equivalent to skipBytes(-1) for the reverse BytesReader.
      in.setPosition(in.getPosition() + 1);
      arc.nextArc = in.getPosition();
      readNextRealArc(arc, in);
    }
    assert(arc.isLast());
    return arc;
  }
}

FST::Arc* FST::findTargetArc(int labelToMatch, const Arc& follow, Arc& arc, BytesReader& in) {
  if (labelToMatch == END_LABEL) {
    if (follow.isFinal()) {
      if (follow.target <= 0) {
        arc.flags = static_cast<int8_t>(BIT_LAST_ARC);
      } else {
        arc.flags = 0;
        arc.nextArc = follow.target;
      }
      arc.output    = follow.nextFinalOutput;
      arc.label     = END_LABEL;
      arc.nodeFlags = arc.flags;
      return &arc;
    } else {
      return nullptr;
    }
  }

  if (!targetHasArcs(follow)) {
    return nullptr;
  }

  in.setPosition(follow.target);

  int8_t nodeFlags = arc.nodeFlags = in.readByte();

  if (nodeFlags == ARCS_FOR_DIRECT_ADDRESSING) {
    arc.numArcs     = in.readVInt();   // actually labelRange
    arc.bytesPerArc = in.readVInt();
    readPresenceBytes(arc, in);
    arc.firstLabel   = readLabel(in);
    arc.posArcsStart = in.getPosition();

    int arcIndex = labelToMatch - arc.firstLabel;
    if (arcIndex < 0 || arcIndex >= arc.numArcs) {
      return nullptr;  // Before or after label range.
    }
    in.setPosition(arc.bitTableStart);
    if (!BitTableUtil::isBitSet(arcIndex, in)) {
      return nullptr;  // Arc missing in the range.
    }
    return &readArcByDirectAddressing(arc, in, arcIndex);

  } else if (nodeFlags == ARCS_FOR_BINARY_SEARCH) {
    arc.numArcs      = in.readVInt();
    arc.bytesPerArc  = in.readVInt();
    arc.posArcsStart = in.getPosition();

    // Binary search over fixed-length arcs.
    int low  = 0;
    int high = arc.numArcs - 1;
    while (low <= high) {
      int mid = (low + high) >> 1;  // unsigned shift to avoid signed overflow
      // +1 to skip past the arc flags byte, then read the label.
      in.setPosition(arc.posArcsStart - (arc.bytesPerArc * mid + 1));
      int midLabel = readLabel(in);
      int cmp = midLabel - labelToMatch;
      if (cmp < 0) {
        low = mid + 1;
      } else if (cmp > 0) {
        high = mid - 1;
      } else {
        arc.arcIdx = mid - 1;
        return &readNextRealArc(arc, in);
      }
    }
    return nullptr;
  }

  // Linear scan.
  readFirstRealTargetArc(follow.target, arc, in);
  while (true) {
    if (arc.label == labelToMatch) {
      return &arc;
    } else if (arc.label > labelToMatch) {
      return nullptr;
    } else if (arc.isLast()) {
      return nullptr;
    } else {
      readNextRealArc(arc, in);
    }
  }
}

std::unique_ptr<BytesReader> FST::getBytesReader() {
  if (bytes_) {
    return bytes_->getReverseReader();
  }
  return fstStore_->getReverseBytesReader();
}

// =============================================================================
// Writer side — Phase 4
// =============================================================================

FST::FST(InputType inputType, std::shared_ptr<Outputs> outputs, int bytesPageBits)
    : inputType_(inputType),
      startNode_(-1),
      version_(VERSION_CURRENT),
      outputs_(std::move(outputs)),
      bytes_(std::make_unique<BytesStore>(bytesPageBits)) {
  // Pad byte 0 so that no real node gets address 0 (reserved = NON_FINAL_END_NODE).
  bytes_->writeByte(static_cast<uint8_t>(0));
}

void FST::setEmptyOutput(const lucene::BytesRef& v) {
  if (emptyOutput_.has_value()) {
    // merge: concatenate (ByteSequenceOutputs merges by preferring non-empty or first)
    // Java uses outputs.merge(emptyOutput, v) — for ByteSequenceOutputs that is add(emptyOutput, v)?
    // Actually Outputs::merge for ByteSequenceOutputs: returns v if emptyOutput is NO_OUTPUT,
    // else returns emptyOutput.  For our specialisation, merge isn't on Outputs base; use add.
    emptyOutput_ = outputs_->add(*emptyOutput_, v);
  } else {
    emptyOutput_ = v;
  }
}

void FST::finish(int64_t newStartNode) {
  assert(newStartNode <= bytes_->getPosition());
  if (startNode_ != -1) {
    throw std::runtime_error("FST::finish called twice");
  }
  if (newStartNode == FINAL_END_NODE && emptyOutput_.has_value()) {
    newStartNode = 0;
  }
  startNode_ = newStartNode;
  bytes_->finish();
}

void FST::save(lucene::store::DataOutput& metaOut, lucene::store::DataOutput& dataOut) {
  if (startNode_ == -1) {
    throw std::runtime_error("FST::save called before finish()");
  }

  // Write codec header.
  lucene::codecs::CodecUtil::writeHeader(metaOut, "FST", VERSION_CURRENT);

  // Write empty-string output (if any).
  if (emptyOutput_.has_value()) {
    metaOut.writeByte(static_cast<uint8_t>(1));

    // Serialize the empty output via a temporary VectorDataOutput.
    // We must reverse it (Java does this too for the empty-output bytes).
    // Use a small BytesStore to match Java's ByteBuffersDataOutput approach.
    BytesStore ros(10);
    outputs_->writeFinalOutput(*emptyOutput_, ros);
    int64_t emptyLen = ros.getPosition();

    // Copy bytes out and reverse them.
    std::vector<uint8_t> emptyBytes(static_cast<std::size_t>(emptyLen));
    {
      // Write all bytes to a temp vector via writeTo on a trivial DataOutput.
      struct VecOut : lucene::store::DataOutput {
        std::vector<uint8_t>& buf;
        explicit VecOut(std::vector<uint8_t>& b) : buf(b) {}
        void writeByte(uint8_t b) override { buf.push_back(b); }
        void writeBytes(const uint8_t* s, size_t n) override {
          buf.insert(buf.end(), s, s + n);
        }
      } vo(emptyBytes);
      // Can't use writeTo directly since emptyBytes is already sized; use ros
      // to write directly into the vector.
    }
    // Actually use BytesStore's writeTo properly.
    emptyBytes.clear();
    {
      struct VecOut : lucene::store::DataOutput {
        std::vector<uint8_t>& buf;
        explicit VecOut(std::vector<uint8_t>& b) : buf(b) {}
        void writeByte(uint8_t b) override { buf.push_back(b); }
        void writeBytes(const uint8_t* s, size_t n) override {
          buf.insert(buf.end(), s, s + n);
        }
      } vo(emptyBytes);
      ros.writeTo(vo);
    }

    // Reverse in-place (matches Java).
    const std::size_t halfLen = emptyBytes.size() / 2;
    for (std::size_t i = 0; i < halfLen; ++i) {
      std::swap(emptyBytes[i], emptyBytes[emptyBytes.size() - 1 - i]);
    }

    metaOut.writeVInt(static_cast<int32_t>(emptyBytes.size()));
    if (!emptyBytes.empty()) {
      metaOut.writeBytes(emptyBytes.data(), emptyBytes.size());
    }
  } else {
    metaOut.writeByte(static_cast<uint8_t>(0));
  }

  // Write input type byte.
  uint8_t t;
  switch (inputType_) {
    case InputType::BYTE1: t = 0; break;
    case InputType::BYTE2: t = 1; break;
    case InputType::BYTE4: t = 2; break;
    default: t = 0; break;
  }
  metaOut.writeByte(t);

  // Write startNode and byte count, then raw BytesStore bytes.
  metaOut.writeVLong(startNode_);
  if (bytes_) {
    int64_t numBytes = bytes_->getPosition();
    metaOut.writeVLong(numBytes);
    bytes_->writeTo(dataOut);
  } else if (fstStore_) {
    // Reading an existing FST: write back via fstStore.
    // This path shouldn't normally be called on a freshly compiled FST,
    // but handle it for completeness.
    int64_t sz = static_cast<int64_t>(fstStore_->size());
    metaOut.writeVLong(sz);
    fstStore_->writeTo(dataOut);
  }
}

int64_t FST::ramBytesUsed() const {
  if (fstStore_) {
    return static_cast<int64_t>(sizeof(FST)) + fstStore_->size();
  } else if (bytes_) {
    return static_cast<int64_t>(sizeof(FST)) + bytes_->getPosition();
  }
  return static_cast<int64_t>(sizeof(FST));
}

}
  // namespace lucene::util::fst
