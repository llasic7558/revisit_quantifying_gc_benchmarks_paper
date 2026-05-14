// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FSTEnum.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "FSTEnum.hpp"
#include "BitTableUtil.hpp"

#include <cassert>
#include <stdexcept>

namespace lucene::util::fst {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

FSTEnum::FSTEnum(FST& fst)
    : fst_(fst),
      NO_OUTPUT_(fst.getOutputs()->getNoOutput()),
      fstReader_(fst.getBytesReader()),
      upto_(0),
      targetLength_(0) {
  // Start with 10 slots (matches Java initial array size).
  arcs_.resize(10);
  output_.resize(10, NO_OUTPUT_);

  fst_.getFirstArc(getArc(0));
  output_[0] = NO_OUTPUT_;
}

// ---------------------------------------------------------------------------
// getArc — lazily initialised (Arc default-constructed = ok)
// ---------------------------------------------------------------------------

FST::Arc& FSTEnum::getArc(int idx) {
  // arcs_ is grown by incr(); here we just return by index.
  return arcs_[static_cast<size_t>(idx)];
}

// ---------------------------------------------------------------------------
// incr — push one level deeper, growing arrays if needed
// ---------------------------------------------------------------------------

void FSTEnum::incr() {
  ++upto_;
  grow();  // let subclass grow its per-level buffer (current bytes)
  if (static_cast<int>(arcs_.size()) <= upto_) {
    // Grow ~1.5x, matching Java's ArrayUtil.oversize logic.
    size_t newSize = static_cast<size_t>(upto_) + (upto_ >> 1) + 2;
    arcs_.resize(newSize);
    output_.resize(newSize, NO_OUTPUT_);
  }
}

// ---------------------------------------------------------------------------
// rewindPrefix — rewind to the shared prefix of current and target
// ---------------------------------------------------------------------------

void FSTEnum::rewindPrefix() {
  if (upto_ == 0) {
    upto_ = 1;
    fst_.readFirstTargetArc(getArc(0), getArc(1), *fstReader_);
    return;
  }

  const int currentLimit = upto_;
  upto_ = 1;
  while (upto_ < currentLimit && upto_ <= targetLength_ + 1) {
    const int cmp = getCurrentLabel() - getTargetLabel();
    if (cmp < 0) {
      // seek forward
      break;
    } else if (cmp > 0) {
      // seek backwards — reset this arc to the first arc of the node
      fst_.readFirstTargetArc(getArc(upto_ - 1), getArc(upto_), *fstReader_);
      break;
    }
    ++upto_;
  }
}

// ---------------------------------------------------------------------------
// pushFirst — recurse from current arc appending first arc to final node
// ---------------------------------------------------------------------------

void FSTEnum::pushFirst() {
  FST::Arc* arc = &arcs_[static_cast<size_t>(upto_)];
  assert(arc != nullptr);

  while (true) {
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                arc->output);
    if (arc->label == FST::END_LABEL) {
      break;
    }
    setCurrentLabel(arc->label);
    // Snapshot the current arc before incr(): incr() may reallocate arcs_,
    // invalidating the `arc` pointer.  readFirstTargetArc only needs the
    // follow arc's isFinal/target/nextFinalOutput fields, all of which are
    // captured in the by-value copy below.
    const FST::Arc followArc = *arc;
    incr();

    FST::Arc& nextArc = getArc(upto_);
    fst_.readFirstTargetArc(followArc, nextArc, *fstReader_);
    arc = &nextArc;
  }
}

// ---------------------------------------------------------------------------
// pushLast — recurse from current arc appending last arc to final node
// ---------------------------------------------------------------------------

void FSTEnum::pushLast() {
  FST::Arc* arc = &arcs_[static_cast<size_t>(upto_)];
  assert(arc != nullptr);

  while (true) {
    setCurrentLabel(arc->label);
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                arc->output);
    if (arc->label == FST::END_LABEL) {
      break;
    }
    // Snapshot the current arc before incr(): incr() may reallocate arcs_,
    // invalidating the `arc` pointer.  readLastTargetArc only needs the
    // follow arc's target/isFinal/nextFinalOutput fields.
    const FST::Arc followArc = *arc;
    incr();
    arc = &fst_.readLastTargetArc(followArc, getArc(upto_), *fstReader_);
  }
}

// ---------------------------------------------------------------------------
// readNextArcLabel — peek at the label of the arc that follows `arc`
// ---------------------------------------------------------------------------

int FSTEnum::readNextArcLabel(FST::Arc& arc, BytesReader& in) {
  assert(!arc.isLast());

  if (arc.label == FST::END_LABEL) {
    // Next arc is the first real arc of a node.
    in.setPosition(arc.nextArc);
    int8_t flags = static_cast<int8_t>(in.readByte());
    if (flags == FST::ARCS_FOR_BINARY_SEARCH || flags == FST::ARCS_FOR_DIRECT_ADDRESSING) {
      int numArcs = in.readVInt();
      in.readVInt();  // skip bytesPerArc
      if (flags == FST::ARCS_FOR_BINARY_SEARCH) {
        in.readByte();  // skip first arc flags
      } else {
        // ARCS_FOR_DIRECT_ADDRESSING: skip presence bytes
        in.skipBytes(static_cast<size_t>((numArcs + 7) >> 3));
      }
    }
    // fall through to readLabel
  } else {
    if (arc.bytesPerArc != 0) {
      // Fixed-length arcs.
      if (arc.nodeFlags == FST::ARCS_FOR_BINARY_SEARCH) {
        // Point to next arc flags byte, then -1 to back up to label.
        in.setPosition(arc.posArcsStart -
                       static_cast<int64_t>(1 + arc.arcIdx) *
                           static_cast<int64_t>(arc.bytesPerArc) - 1);
      } else {
        // ARCS_FOR_DIRECT_ADDRESSING: label = firstLabel + nextIndex
        assert(arc.nodeFlags == FST::ARCS_FOR_DIRECT_ADDRESSING);
        in.setPosition(arc.bitTableStart);
        int nextIndex = BitTableUtil::nextBitSet(arc.arcIdx,
                            (arc.numArcs + 7) >> 3, in);
        assert(nextIndex != -1);
        return arc.firstLabel + nextIndex;
      }
    } else {
      // Variable-length arcs: position to nextArc - 1 (skip flags).
      in.setPosition(arc.nextArc - 1);
    }
  }
  return fst_.readLabel(in);
}

// ---------------------------------------------------------------------------
// binarySearch — binary search over ARCS_FOR_BINARY_SEARCH node
// ---------------------------------------------------------------------------

int FSTEnum::binarySearch(FST::Arc& arc, int targetLabel, BytesReader& in) {
  assert(arc.nodeFlags == FST::ARCS_FOR_BINARY_SEARCH);
  int low  = arc.arcIdx;  // matches Java: arc.arcIdx() which starts at 0
  int high = arc.numArcs - 1;
  while (low <= high) {
    int mid = static_cast<int>(static_cast<unsigned int>(low + high) >> 1);
    in.setPosition(arc.posArcsStart);
    in.skipBytes(static_cast<size_t>(static_cast<int64_t>(arc.bytesPerArc) * mid + 1));
    int midLabel = fst_.readLabel(in);
    int cmp = midLabel - targetLabel;
    if (cmp < 0) {
      low = mid + 1;
    } else if (cmp > 0) {
      high = mid - 1;
    } else {
      return mid;
    }
  }
  return -1 - low;
}

// ---------------------------------------------------------------------------
// doNext
// ---------------------------------------------------------------------------

void FSTEnum::doNext() {
  if (upto_ == 0) {
    upto_ = 1;
    fst_.readFirstTargetArc(getArc(0), getArc(1), *fstReader_);
  } else {
    // pop until we find an arc that is not the last
    while (arcs_[static_cast<size_t>(upto_)].isLast()) {
      --upto_;
      if (upto_ == 0) {
        return;
      }
    }
    fst_.readNextArc(arcs_[static_cast<size_t>(upto_)], *fstReader_);
  }
  pushFirst();
}

// ---------------------------------------------------------------------------
// doSeekCeil helpers
// ---------------------------------------------------------------------------

FST::Arc* FSTEnum::doSeekCeilArrayDirectAddressing(FST::Arc& arc,
                                                    int targetLabel,
                                                    BytesReader& in) {
  int targetIndex = targetLabel - arc.firstLabel;
  if (targetIndex >= arc.numArcs) {
    // Target is beyond label range — rollback to last fork.
    --upto_;
    while (true) {
      if (upto_ == 0) return nullptr;
      FST::Arc& prevArc = getArc(upto_);
      if (!prevArc.isLast()) {
        fst_.readNextArc(prevArc, *fstReader_);
        pushFirst();
        return nullptr;
      }
      --upto_;
    }
  } else {
    if (targetIndex < 0) {
      targetIndex = -1;
    } else {
      in.setPosition(arc.bitTableStart);
      if (BitTableUtil::isBitSet(targetIndex, in)) {
        fst_.readArcByDirectAddressing(arc, in, targetIndex);
        assert(arc.label == targetLabel);
        output_[static_cast<size_t>(upto_)] =
            fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                    arc.output);
        if (targetLabel == FST::END_LABEL) return nullptr;
        setCurrentLabel(arc.label);
        incr();
        return &fst_.readFirstTargetArc(arc, getArc(upto_), *fstReader_);
      }
    }
    // Not found — read the ceiling arc.
    in.setPosition(arc.bitTableStart);
    int ceilIndex = BitTableUtil::nextBitSet(targetIndex,
                        (arc.numArcs + 7) >> 3, in);
    assert(ceilIndex != -1);
    fst_.readArcByDirectAddressing(arc, in, ceilIndex);
    assert(arc.label > targetLabel);
    pushFirst();
    return nullptr;
  }
}

FST::Arc* FSTEnum::doSeekCeilArrayPacked(FST::Arc& arc, int targetLabel,
                                          BytesReader& in) {
  int idx = binarySearch(arc, targetLabel, in);
  if (idx >= 0) {
    // Match
    fst_.readArcByIndex(arc, in, idx);
    assert(arc.arcIdx == idx);
    assert(arc.label == targetLabel);
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                arc.output);
    if (targetLabel == FST::END_LABEL) return nullptr;
    setCurrentLabel(arc.label);
    incr();
    return &fst_.readFirstTargetArc(arc, getArc(upto_), *fstReader_);
  }
  idx = -1 - idx;
  if (idx == arc.numArcs) {
    // Dead end
    fst_.readArcByIndex(arc, in, idx - 1);
    assert(arc.isLast());
    --upto_;
    while (true) {
      if (upto_ == 0) return nullptr;
      FST::Arc& prevArc = getArc(upto_);
      if (!prevArc.isLast()) {
        fst_.readNextArc(prevArc, *fstReader_);
        pushFirst();
        return nullptr;
      }
      --upto_;
    }
  } else {
    // Ceiling arc
    fst_.readArcByIndex(arc, in, idx);
    assert(arc.label > targetLabel);
    pushFirst();
    return nullptr;
  }
}

FST::Arc* FSTEnum::doSeekCeilList(FST::Arc& arc, int targetLabel) {
  if (arc.label == targetLabel) {
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                arc.output);
    if (targetLabel == FST::END_LABEL) return nullptr;
    setCurrentLabel(arc.label);
    incr();
    return &fst_.readFirstTargetArc(arc, getArc(upto_), *fstReader_);
  } else if (arc.label > targetLabel) {
    pushFirst();
    return nullptr;
  } else if (arc.isLast()) {
    --upto_;
    while (true) {
      if (upto_ == 0) return nullptr;
      FST::Arc& prevArc = getArc(upto_);
      if (!prevArc.isLast()) {
        fst_.readNextArc(prevArc, *fstReader_);
        pushFirst();
        return nullptr;
      }
      --upto_;
    }
  } else {
    fst_.readNextArc(arc, *fstReader_);
    return &arc;
  }
}

// ---------------------------------------------------------------------------
// doSeekCeil
// ---------------------------------------------------------------------------

void FSTEnum::doSeekCeil() {
  rewindPrefix();
  FST::Arc* arc = &getArc(upto_);

  while (arc != nullptr) {
    int tgtLabel = getTargetLabel();
    if (arc->bytesPerArc != 0 && arc->label != FST::END_LABEL) {
      auto in = fst_.getBytesReader();
      if (arc->nodeFlags == FST::ARCS_FOR_DIRECT_ADDRESSING) {
        arc = doSeekCeilArrayDirectAddressing(*arc, tgtLabel, *in);
      } else {
        assert(arc->nodeFlags == FST::ARCS_FOR_BINARY_SEARCH);
        arc = doSeekCeilArrayPacked(*arc, tgtLabel, *in);
      }
    } else {
      arc = doSeekCeilList(*arc, tgtLabel);
    }
  }
}

// ---------------------------------------------------------------------------
// doSeekFloor helpers
// ---------------------------------------------------------------------------

void FSTEnum::findNextFloorArcDirectAddressing(FST::Arc& arc, int targetLabel,
                                                BytesReader& in) {
  assert(arc.nodeFlags == FST::ARCS_FOR_DIRECT_ADDRESSING);
  assert(arc.label != FST::END_LABEL);
  assert(arc.label == arc.firstLabel);
  if (arc.numArcs > 1) {
    int targetIndex = targetLabel - arc.firstLabel;
    assert(targetIndex >= 0);
    if (targetIndex >= arc.numArcs) {
      fst_.readLastArcByDirectAddressing(arc, in);
    } else {
      in.setPosition(arc.bitTableStart);
      int floorIndex = BitTableUtil::previousBitSet(targetIndex, in);
      if (floorIndex > 0) {
        fst_.readArcByDirectAddressing(arc, in, floorIndex);
      }
    }
  }
}

void FSTEnum::findNextFloorArcBinarySearch(FST::Arc& arc, int targetLabel,
                                            BytesReader& in) {
  assert(arc.nodeFlags == FST::ARCS_FOR_BINARY_SEARCH);
  assert(arc.label != FST::END_LABEL);
  assert(arc.arcIdx == 0);
  if (arc.numArcs > 1) {
    int idx = binarySearch(arc, targetLabel, in);
    assert(idx != -1);
    if (idx > 1) {
      fst_.readArcByIndex(arc, in, idx - 1);
    } else if (idx < -2) {
      fst_.readArcByIndex(arc, in, -2 - idx);
    }
  }
}

FST::Arc* FSTEnum::backtrackToFloorArc(FST::Arc& arc, int targetLabel,
                                        BytesReader& in) {
  while (true) {
    fst_.readFirstTargetArc(getArc(upto_ - 1), arc, *fstReader_);
    if (arc.label < targetLabel) {
      if (!arc.isLast()) {
        if (arc.bytesPerArc != 0 && arc.label != FST::END_LABEL) {
          if (arc.nodeFlags == FST::ARCS_FOR_BINARY_SEARCH) {
            findNextFloorArcBinarySearch(arc, targetLabel, in);
          } else {
            assert(arc.nodeFlags == FST::ARCS_FOR_DIRECT_ADDRESSING);
            findNextFloorArcDirectAddressing(arc, targetLabel, in);
          }
        } else {
          while (!arc.isLast() && readNextArcLabel(arc, in) < targetLabel) {
            fst_.readNextArc(arc, *fstReader_);
          }
        }
      }
      assert(arc.label < targetLabel);
      pushLast();
      return nullptr;
    }
    --upto_;
    if (upto_ == 0) return nullptr;
    targetLabel = getTargetLabel();
    arc = getArc(upto_);
    // continue loop with updated arc
  }
}

FST::Arc* FSTEnum::doSeekFloorArrayDirectAddressing(FST::Arc& arc,
                                                     int targetLabel,
                                                     BytesReader& in) {
  int targetIndex = targetLabel - arc.firstLabel;
  if (targetIndex < 0) {
    return backtrackToFloorArc(arc, targetLabel, in);
  } else if (targetIndex >= arc.numArcs) {
    fst_.readLastArcByDirectAddressing(arc, in);
    assert(arc.label < targetLabel);
    assert(arc.isLast());
    pushLast();
    return nullptr;
  } else {
    // Within label range.
    in.setPosition(arc.bitTableStart);
    if (BitTableUtil::isBitSet(targetIndex, in)) {
      fst_.readArcByDirectAddressing(arc, in, targetIndex);
      assert(arc.label == targetLabel);
      output_[static_cast<size_t>(upto_)] =
          fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                  arc.output);
      if (targetLabel == FST::END_LABEL) return nullptr;
      setCurrentLabel(arc.label);
      incr();
      return &fst_.readFirstTargetArc(arc, getArc(upto_), *fstReader_);
    }
    // Scan backwards for a floor arc.
    in.setPosition(arc.bitTableStart);
    int floorIndex = BitTableUtil::previousBitSet(targetIndex, in);
    assert(floorIndex != -1);
    fst_.readArcByDirectAddressing(arc, in, floorIndex);
    assert(arc.label < targetLabel);
    pushLast();
    return nullptr;
  }
}

FST::Arc* FSTEnum::doSeekFloorArrayPacked(FST::Arc& arc, int targetLabel,
                                           BytesReader& in) {
  int idx = binarySearch(arc, targetLabel, in);
  if (idx >= 0) {
    // Match — recurse
    fst_.readArcByIndex(arc, in, idx);
    assert(arc.arcIdx == idx);
    assert(arc.label == targetLabel);
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                arc.output);
    if (targetLabel == FST::END_LABEL) return nullptr;
    setCurrentLabel(arc.label);
    incr();
    return &fst_.readFirstTargetArc(arc, getArc(upto_), *fstReader_);
  } else if (idx == -1) {
    // Before first arc.
    return backtrackToFloorArc(arc, targetLabel, in);
  } else {
    // Floor arc: idx = -1 - (floor + 1), so floor = -2 - idx.
    fst_.readArcByIndex(arc, in, -2 - idx);
    assert(arc.label < targetLabel);
    pushLast();
    return nullptr;
  }
}

FST::Arc* FSTEnum::doSeekFloorList(FST::Arc& arc, int targetLabel) {
  if (arc.label == targetLabel) {
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                arc.output);
    if (targetLabel == FST::END_LABEL) return nullptr;
    setCurrentLabel(arc.label);
    incr();
    return &fst_.readFirstTargetArc(arc, getArc(upto_), *fstReader_);
  } else if (arc.label > targetLabel) {
    while (true) {
      fst_.readFirstTargetArc(getArc(upto_ - 1), arc, *fstReader_);
      if (arc.label < targetLabel) {
        while (!arc.isLast() &&
               readNextArcLabel(arc, *fstReader_) < targetLabel) {
          fst_.readNextArc(arc, *fstReader_);
        }
        pushLast();
        return nullptr;
      }
      --upto_;
      if (upto_ == 0) return nullptr;
      targetLabel = getTargetLabel();
      arc = getArc(upto_);
    }
  } else if (!arc.isLast()) {
    if (readNextArcLabel(arc, *fstReader_) > targetLabel) {
      pushLast();
      return nullptr;
    } else {
      return &fst_.readNextArc(arc, *fstReader_);
    }
  } else {
    pushLast();
    return nullptr;
  }
}

// ---------------------------------------------------------------------------
// doSeekFloor
// ---------------------------------------------------------------------------

void FSTEnum::doSeekFloor() {
  rewindPrefix();
  FST::Arc* arc = &getArc(upto_);

  while (arc != nullptr) {
    int tgtLabel = getTargetLabel();
    if (arc->bytesPerArc != 0 && arc->label != FST::END_LABEL) {
      auto in = fst_.getBytesReader();
      if (arc->nodeFlags == FST::ARCS_FOR_DIRECT_ADDRESSING) {
        arc = doSeekFloorArrayDirectAddressing(*arc, tgtLabel, *in);
      } else {
        assert(arc->nodeFlags == FST::ARCS_FOR_BINARY_SEARCH);
        arc = doSeekFloorArrayPacked(*arc, tgtLabel, *in);
      }
    } else {
      arc = doSeekFloorList(*arc, tgtLabel);
    }
  }
}

// ---------------------------------------------------------------------------
// doSeekExact
// ---------------------------------------------------------------------------

bool FSTEnum::doSeekExact() {
  rewindPrefix();

  FST::Arc* arc = &getArc(upto_ - 1);
  int tgtLabel  = getTargetLabel();
  auto localReader = fst_.getBytesReader();

  while (true) {
    FST::Arc* nextArc = fst_.findTargetArc(tgtLabel, *arc, getArc(upto_),
                                            *localReader);
    if (nextArc == nullptr) {
      // No match — reset to first arc of this node so caller has a valid state.
      fst_.readFirstTargetArc(*arc, getArc(upto_), *fstReader_);
      return false;
    }
    // Match — accumulate output.
    output_[static_cast<size_t>(upto_)] =
        fst_.getOutputs()->add(output_[static_cast<size_t>(upto_ - 1)],
                                nextArc->output);
    if (tgtLabel == FST::END_LABEL) {
      return true;
    }
    setCurrentLabel(tgtLabel);
    incr();
    tgtLabel = getTargetLabel();
    arc = nextArc;
  }
}

}  // namespace lucene::util::fst
