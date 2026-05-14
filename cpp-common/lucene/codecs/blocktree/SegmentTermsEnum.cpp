// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Phase 2 Task 18.

#include "SegmentTermsEnum.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>

#include "BlockTreeTermsReader.hpp"
#include "FieldReader.hpp"
#include "../../CorruptIndexException.hpp"
#include "../../util/fst/ByteSequenceOutputs.hpp"
#include "../lucene90/Lucene90PostingsReader.hpp"

namespace lucene::codecs::blocktree {

// ---------------------------------------------------------------------------
// FST output helpers
// ---------------------------------------------------------------------------

lucene::BytesRef SegmentTermsEnum::fstOutputsAdd(const lucene::BytesRef& a,
                                                  const lucene::BytesRef& b) {
  return lucene::util::fst::ByteSequenceOutputs::getSingleton().add(a, b);
}

bool SegmentTermsEnum::isNoOutput(const lucene::BytesRef& output) {
  // NO_OUTPUT is the singleton empty BytesRef with bytes.data() pointing to
  // ByteSequenceOutputs::NO_OUTPUT.  We compare by identity (same pointer).
  const lucene::BytesRef& no = lucene::util::fst::ByteSequenceOutputs::getSingleton().getNoOutput();
  return output.bytes.data() == no.bytes.data();
}

// ---------------------------------------------------------------------------
// Term builder helpers
// ---------------------------------------------------------------------------

const lucene::BytesRef& SegmentTermsEnum::termGet() const {
  // Reuse termRef_ to avoid allocation
  const_cast<SegmentTermsEnum*>(this)->termRef_.bytes =
      std::vector<uint8_t>(termBytes_.begin(), termBytes_.begin() + termLength_);
  const_cast<SegmentTermsEnum*>(this)->termRef_.offset = 0;
  const_cast<SegmentTermsEnum*>(this)->termRef_.length = termLength_;
  return termRef_;
}

void SegmentTermsEnum::termGrow(int capacity) {
  if (static_cast<int>(termBytes_.size()) < capacity) {
    termBytes_.resize(static_cast<size_t>(capacity + capacity / 2 + 16));
  }
}

void SegmentTermsEnum::termSetLength(int length) {
  termLength_ = length;
}

void SegmentTermsEnum::termSetByteAt(int pos, uint8_t b) {
  if (pos >= static_cast<int>(termBytes_.size())) {
    termGrow(pos + 1);
  }
  termBytes_[pos] = b;
}

uint8_t SegmentTermsEnum::termByteAt(int pos) const {
  return termBytes_[pos];
}

void SegmentTermsEnum::termCopyBytes(const lucene::BytesRef& source) {
  termGrow(source.length);
  std::memcpy(termBytes_.data(), source.bytes.data() + source.offset,
              static_cast<size_t>(source.length));
  termLength_ = source.length;
}

void SegmentTermsEnum::termClear() {
  termLength_ = 0;
}

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

SegmentTermsEnum::SegmentTermsEnum(FieldReader* fr)
    : fr(fr) {
  // Static frame (ord = -1) used for seek-by-state
  staticFrame = std::make_unique<SegmentTermsEnumFrame>(this, -1);

  if (fr->index_ != nullptr) {
    fstReader_ = fr->index_->getBytesReader();
  }

  // Initialise the arcs array with one slot (index 0 = root arc)
  arcs_.resize(1);

  currentFrame = staticFrame.get();

  if (fr->index_ != nullptr) {
    fr->index_->getFirstArc(arcs_[0]);
    // The root arc must be final (the empty string has an output in the index)
    assert(arcs_[0].isFinal());
  }

  validIndexPrefix_ = 0;
}

// ---------------------------------------------------------------------------
// Lazy index input init
// ---------------------------------------------------------------------------

void SegmentTermsEnum::initIndexInput() {
  if (!in_) {
    // Clone the shared termsIn handle
    auto cloned = fr->parent_->termsIn_->clone();
    in_ = std::dynamic_pointer_cast<lucene::store::IndexInput>(cloned);
    if (!in_) {
      throw std::logic_error("SegmentTermsEnum: termsIn clone not an IndexInput");
    }
  }
}

// ---------------------------------------------------------------------------
// Frame management
// ---------------------------------------------------------------------------

SegmentTermsEnumFrame* SegmentTermsEnum::getFrame(int ord) {
  // Expand stack if needed
  while (static_cast<int>(stack.size()) <= ord) {
    int stackOrd = static_cast<int>(stack.size());
    stack.push_back(std::make_unique<SegmentTermsEnumFrame>(this, stackOrd));
  }
  assert(stack[ord]->ord == ord);
  return stack[ord].get();
}

lucene::util::fst::FST::Arc* SegmentTermsEnum::getArc(int ord) {
  while (static_cast<int>(arcs_.size()) <= ord) {
    arcs_.emplace_back();
  }
  return &arcs_[ord];
}

// ---------------------------------------------------------------------------
// Push frame (from FST output bytes)
// ---------------------------------------------------------------------------

SegmentTermsEnumFrame* SegmentTermsEnum::pushFrame(
    lucene::util::fst::FST::Arc* arc,
    const lucene::BytesRef& frameData,
    int length) {
  scratchReader_.reset(frameData.bytes.data() + frameData.offset, 0, frameData.length);
  const int64_t code = scratchReader_.readVLong();
  const int64_t fpSeek = static_cast<int64_t>(
      static_cast<uint64_t>(code) >> BlockTreeTermsReader::OUTPUT_FLAGS_NUM_BITS);
  SegmentTermsEnumFrame* f = getFrame(1 + currentFrame->ord);
  f->hasTerms    = (code & BlockTreeTermsReader::OUTPUT_FLAG_HAS_TERMS) != 0;
  f->hasTermsOrig = f->hasTerms;
  f->isFloor     = (code & BlockTreeTermsReader::OUTPUT_FLAG_IS_FLOOR) != 0;
  if (f->isFloor) {
    f->setFloorData(scratchReader_, frameData);
  }
  return pushFrame(arc, fpSeek, length);
}

// ---------------------------------------------------------------------------
// Push frame (at known fp)
// ---------------------------------------------------------------------------

SegmentTermsEnumFrame* SegmentTermsEnum::pushFrame(
    lucene::util::fst::FST::Arc* arc,
    int64_t fp, int length) {
  SegmentTermsEnumFrame* f = getFrame(1 + currentFrame->ord);
  if (arc != nullptr) {
    f->arc.copyFrom(*arc);
    f->hasArc = true;
  } else {
    f->hasArc = false;
  }

  if (f->fpOrig == fp && f->nextEnt != -1) {
    // Reuse: frame already loaded, just rewind if needed
    if (f->ord > targetBeforeCurrentLength_) {
      f->rewind();
    }
    assert(length == f->prefix);
  } else {
    f->nextEnt       = -1;
    f->prefix        = length;
    f->state->termBlockOrd = 0;
    f->fpOrig = f->fp = fp;
    f->lastSubFP     = -1;
  }
  return f;
}

// ---------------------------------------------------------------------------
// seekExact(BytesRef)
// ---------------------------------------------------------------------------

bool SegmentTermsEnum::seekExact(const lucene::BytesRef& target) {
  if (fr->index_ == nullptr) {
    throw std::logic_error("terms index was not loaded");
  }

  // Fast path: target outside field range
  if (fr->size() > 0) {
    auto minOpt = fr->getMin();
    auto maxOpt = fr->getMax();
    if (minOpt && target < *minOpt) return false;
    if (maxOpt && target > *maxOpt) return false;
  }

  termGrow(1 + target.length);
  eof_ = false;

  // Pre-allocate arcs_ so that subsequent getArc(1..target.length) calls during
  // the FST walk never trigger a vector reallocation.  A reallocation would
  // invalidate the raw `arc` pointer we keep across loop iterations, causing
  // silent use-after-free of a dangling pointer (the root cause of seekExact
  // returning false for multi-char terms on large indexes).
  getArc(target.length + 1);

  lucene::util::fst::FST::Arc* arc;
  int targetUpto;
  lucene::BytesRef output;

  targetBeforeCurrentLength_ = currentFrame->ord;

  if (currentFrame != staticFrame.get()) {
    // Re-use existing seek state
    arc = &arcs_[0];
    assert(arc->isFinal());
    output = arc->output;
    targetUpto = 0;

    SegmentTermsEnumFrame* lastFrame = stack[0].get();
    assert(validIndexPrefix_ <= termLength_);

    const int targetLimit = std::min(target.length, validIndexPrefix_);
    int cmp = 0;

    while (targetUpto < targetLimit) {
      cmp = (termByteAt(targetUpto) & 0xFF) -
            (target.bytes[target.offset + targetUpto] & 0xFF);
      if (cmp != 0) break;
      arc = getArc(1 + targetUpto);
      if (!isNoOutput(arc->output)) {
        output = fstOutputsAdd(output, arc->output);
      }
      if (arc->isFinal()) {
        lastFrame = stack[1 + lastFrame->ord].get();
      }
      ++targetUpto;
    }

    if (cmp == 0) {
      const int targetUptoMid = targetUpto;
      const int targetLimit2 = std::min(target.length, termLength_);
      while (targetUpto < targetLimit2) {
        cmp = (termByteAt(targetUpto) & 0xFF) -
              (target.bytes[target.offset + targetUpto] & 0xFF);
        if (cmp != 0) break;
        ++targetUpto;
      }
      if (cmp == 0) {
        cmp = termLength_ - target.length;
      }
      targetUpto = targetUptoMid;
    }

    if (cmp < 0) {
      currentFrame = lastFrame;
    } else if (cmp > 0) {
      targetBeforeCurrentLength_ = lastFrame->ord;
      currentFrame = lastFrame;
      currentFrame->rewind();
    } else {
      // Exact match against current term
      assert(termLength_ == target.length);
      if (termExists) {
        return true;
      }
    }
  } else {
    targetBeforeCurrentLength_ = -1;
    arc = &arcs_[0];
    fr->index_->getFirstArc(*arc);
    assert(arc->isFinal());
    output = arc->output;
    currentFrame = staticFrame.get();
    targetUpto = 0;
    currentFrame = pushFrame(arc,
        fstOutputsAdd(output, arc->nextFinalOutput), 0);
  }

  // Walk the FST index
  while (targetUpto < target.length) {
    const int targetLabel = target.bytes[target.offset + targetUpto] & 0xFF;
    lucene::util::fst::FST::Arc* nextArc =
        fr->index_->findTargetArc(targetLabel, *arc, *getArc(1 + targetUpto),
                                   *fstReader_);

    if (nextArc == nullptr) {
      // Index exhausted
      validIndexPrefix_ = currentFrame->prefix;
      currentFrame->scanToFloorFrame(target);

      if (!currentFrame->hasTerms) {
        termExists = false;
        termSetByteAt(targetUpto, static_cast<uint8_t>(targetLabel));
        termSetLength(1 + targetUpto);
        return false;
      }

      currentFrame->loadBlock();
      const auto result = currentFrame->scanToTerm(target, true);
      return (result == lucene::index::SeekStatus::FOUND);
    } else {
      arc = nextArc;
      termSetByteAt(targetUpto, static_cast<uint8_t>(targetLabel));
      if (!isNoOutput(arc->output)) {
        output = fstOutputsAdd(output, arc->output);
      }
      ++targetUpto;

      if (arc->isFinal()) {
        currentFrame = pushFrame(arc,
            fstOutputsAdd(output, arc->nextFinalOutput), targetUpto);
      }
    }
  }

  validIndexPrefix_ = currentFrame->prefix;
  currentFrame->scanToFloorFrame(target);

  if (!currentFrame->hasTerms) {
    termExists = false;
    termSetLength(targetUpto);
    return false;
  }

  currentFrame->loadBlock();
  const auto result = currentFrame->scanToTerm(target, true);
  return (result == lucene::index::SeekStatus::FOUND);
}

// ---------------------------------------------------------------------------
// seekCeil(BytesRef)
// ---------------------------------------------------------------------------

lucene::index::SeekStatus SegmentTermsEnum::seekCeil(const lucene::BytesRef& target) {
  if (fr->index_ == nullptr) {
    throw std::logic_error("terms index was not loaded");
  }

  termGrow(1 + target.length);
  eof_ = false;

  // Same pre-allocation fix as seekExact: prevent arcs_ reallocation during
  // the FST walk which would invalidate the raw `arc` pointer.
  getArc(target.length + 1);

  lucene::util::fst::FST::Arc* arc;
  int targetUpto;
  lucene::BytesRef output;

  targetBeforeCurrentLength_ = currentFrame->ord;

  if (currentFrame != staticFrame.get()) {
    arc = &arcs_[0];
    assert(arc->isFinal());
    output = arc->output;
    targetUpto = 0;

    SegmentTermsEnumFrame* lastFrame = stack[0].get();
    assert(validIndexPrefix_ <= termLength_);

    const int targetLimit = std::min(target.length, validIndexPrefix_);
    int cmp = 0;

    while (targetUpto < targetLimit) {
      cmp = (termByteAt(targetUpto) & 0xFF) -
            (target.bytes[target.offset + targetUpto] & 0xFF);
      if (cmp != 0) break;
      arc = getArc(1 + targetUpto);
      if (!isNoOutput(arc->output)) {
        output = fstOutputsAdd(output, arc->output);
      }
      if (arc->isFinal()) {
        lastFrame = stack[1 + lastFrame->ord].get();
      }
      ++targetUpto;
    }

    if (cmp == 0) {
      const int targetUptoMid = targetUpto;
      const int targetLimit2 = std::min(target.length, termLength_);
      while (targetUpto < targetLimit2) {
        cmp = (termByteAt(targetUpto) & 0xFF) -
              (target.bytes[target.offset + targetUpto] & 0xFF);
        if (cmp != 0) break;
        ++targetUpto;
      }
      if (cmp == 0) {
        cmp = termLength_ - target.length;
      }
      targetUpto = targetUptoMid;
    }

    if (cmp < 0) {
      currentFrame = lastFrame;
    } else if (cmp > 0) {
      targetBeforeCurrentLength_ = 0;
      currentFrame = lastFrame;
      currentFrame->rewind();
    } else {
      assert(termLength_ == target.length);
      if (termExists) {
        return lucene::index::SeekStatus::FOUND;
      }
    }
  } else {
    targetBeforeCurrentLength_ = -1;
    arc = &arcs_[0];
    fr->index_->getFirstArc(*arc);
    assert(arc->isFinal());
    output = arc->output;
    currentFrame = staticFrame.get();
    targetUpto = 0;
    currentFrame = pushFrame(arc,
        fstOutputsAdd(output, arc->nextFinalOutput), 0);
  }

  // Walk the FST index
  while (targetUpto < target.length) {
    const int targetLabel = target.bytes[target.offset + targetUpto] & 0xFF;
    lucene::util::fst::FST::Arc* nextArc =
        fr->index_->findTargetArc(targetLabel, *arc, *getArc(1 + targetUpto),
                                   *fstReader_);

    if (nextArc == nullptr) {
      validIndexPrefix_ = currentFrame->prefix;
      currentFrame->scanToFloorFrame(target);
      currentFrame->loadBlock();

      const auto result = currentFrame->scanToTerm(target, false);
      if (result == lucene::index::SeekStatus::END) {
        termCopyBytes(target);
        termExists = false;
        if (next() != nullptr) {
          return lucene::index::SeekStatus::NOT_FOUND;
        } else {
          return lucene::index::SeekStatus::END;
        }
      } else {
        return result;
      }
    } else {
      arc = nextArc;
      termSetByteAt(targetUpto, static_cast<uint8_t>(targetLabel));
      if (!isNoOutput(arc->output)) {
        output = fstOutputsAdd(output, arc->output);
      }
      ++targetUpto;
      if (arc->isFinal()) {
        currentFrame = pushFrame(arc,
            fstOutputsAdd(output, arc->nextFinalOutput), targetUpto);
      }
    }
  }

  validIndexPrefix_ = currentFrame->prefix;
  currentFrame->scanToFloorFrame(target);
  currentFrame->loadBlock();

  const auto result = currentFrame->scanToTerm(target, false);
  if (result == lucene::index::SeekStatus::END) {
    termCopyBytes(target);
    termExists = false;
    if (next() != nullptr) {
      return lucene::index::SeekStatus::NOT_FOUND;
    } else {
      return lucene::index::SeekStatus::END;
    }
  } else {
    return result;
  }
}

// ---------------------------------------------------------------------------
// seekExact(BytesRef, TermState)
// ---------------------------------------------------------------------------

void SegmentTermsEnum::seekExact(const lucene::BytesRef& target,
                                  const lucene::codecs::BlockTermState& otherState) {
  eof_ = false;
  const lucene::BytesRef current = termGet();
  if (current != target || !termExists) {
    currentFrame = staticFrame.get();
    currentFrame->state->copyFrom(otherState);
    termCopyBytes(target);
    currentFrame->metaDataUpto = currentFrame->getTermBlockOrd();
    assert(currentFrame->metaDataUpto > 0);
    validIndexPrefix_ = 0;
  }
}

// ---------------------------------------------------------------------------
// seekExact(long ord)
// ---------------------------------------------------------------------------

void SegmentTermsEnum::seekExact(int64_t /*ord*/) {
  throw std::logic_error("SegmentTermsEnum::seekExact(long) not supported");
}

int64_t SegmentTermsEnum::ord() const {
  throw std::logic_error("SegmentTermsEnum::ord() not supported");
}

// ---------------------------------------------------------------------------
// next()
// ---------------------------------------------------------------------------

const lucene::BytesRef* SegmentTermsEnum::next() {
  if (!in_) {
    // Fresh TermsEnum — push root frame
    lucene::util::fst::FST::Arc* arc = nullptr;
    if (fr->index_ != nullptr) {
      arc = &arcs_[0];
      fr->index_->getFirstArc(*arc);
      assert(arc->isFinal());
    }
    currentFrame = pushFrame(arc, fr->rootCode_, 0);
    currentFrame->loadBlock();
  }

  targetBeforeCurrentLength_ = currentFrame->ord;
  assert(!eof_);

  if (currentFrame == staticFrame.get()) {
    // Re-seek to pending term
    const lucene::BytesRef t = termGet();
    const bool result = seekExact(t);
    (void)result;
    assert(result);
  }

  // Pop exhausted blocks
  while (currentFrame->nextEnt == currentFrame->entCount) {
    if (!currentFrame->isLastInFloor) {
      currentFrame->loadNextFloorBlock();
      break;
    } else {
      if (currentFrame->ord == 0) {
        // All terms exhausted
        eof_ = true;
        termClear();
        validIndexPrefix_ = 0;
        currentFrame->rewind();
        termExists = false;
        return nullptr;
      }
      const int64_t lastFP = currentFrame->fpOrig;
      currentFrame = stack[currentFrame->ord - 1].get();

      if (currentFrame->nextEnt == -1 || currentFrame->lastSubFP != lastFP) {
        currentFrame->scanToFloorFrame(termGet());
        currentFrame->loadBlock();
        currentFrame->scanToSubBlock(lastFP);
      }

      validIndexPrefix_ = std::min(validIndexPrefix_, currentFrame->prefix);
    }
  }

  // Descend into sub-blocks until we reach a term
  while (true) {
    if (currentFrame->next()) {
      // Sub-block — push and continue
      currentFrame = pushFrame(nullptr, currentFrame->lastSubFP, termLength_);
      currentFrame->loadBlock();
    } else {
      // Term found
      const lucene::BytesRef& t = termGet();
      termRef_ = t;
      return &termRef_;
    }
  }
}

// ---------------------------------------------------------------------------
// term()
// ---------------------------------------------------------------------------

const lucene::BytesRef* SegmentTermsEnum::term() const {
  assert(!eof_);
  const lucene::BytesRef& t = termGet();
  const_cast<SegmentTermsEnum*>(this)->termRef_ = t;
  return &termRef_;
}

// ---------------------------------------------------------------------------
// docFreq() / totalTermFreq()
// ---------------------------------------------------------------------------

int32_t SegmentTermsEnum::docFreq() {
  assert(!eof_);
  currentFrame->decodeMetaData();
  return currentFrame->state->docFreq;
}

int64_t SegmentTermsEnum::totalTermFreq() {
  assert(!eof_);
  currentFrame->decodeMetaData();
  return currentFrame->state->totalTermFreq;
}

// ---------------------------------------------------------------------------
// postings() / impacts()
// ---------------------------------------------------------------------------

std::unique_ptr<lucene::index::PostingsEnum> SegmentTermsEnum::postings(
    lucene::index::PostingsEnum* reuse, int flags) {
  assert(!eof_);
  currentFrame->decodeMetaData();
  auto* pr = dynamic_cast<lucene::codecs::lucene90::Lucene90PostingsReader*>(
      fr->parent_->postingsReader_.get());
  if (!pr) throw std::logic_error("SegmentTermsEnum: postingsReader is not Lucene90PostingsReader");
  return pr->postings(fr->fieldInfo_, *currentFrame->state, reuse, flags);
}

std::unique_ptr<lucene::index::PostingsEnum> SegmentTermsEnum::impacts(int flags) {
  assert(!eof_);
  currentFrame->decodeMetaData();
  auto* pr = dynamic_cast<lucene::codecs::lucene90::Lucene90PostingsReader*>(
      fr->parent_->postingsReader_.get());
  if (!pr) throw std::logic_error("SegmentTermsEnum: postingsReader is not Lucene90PostingsReader");
  return pr->impacts(fr->fieldInfo_, *currentFrame->state, flags);
}

// ---------------------------------------------------------------------------
// termState()
// ---------------------------------------------------------------------------

std::unique_ptr<lucene::codecs::BlockTermState> SegmentTermsEnum::termState() {
  assert(!eof_);
  currentFrame->decodeMetaData();
  // Clone: create a new BlockTermState with the same values
  auto ts = fr->parent_->postingsReader_->newTermState();
  ts->copyFrom(*currentFrame->state);
  return ts;
}

}  // namespace lucene::codecs::blocktree
