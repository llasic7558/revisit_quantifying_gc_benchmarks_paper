// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/BytesRefFSTEnum.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "BytesRefFSTEnum.hpp"

#include <cassert>

namespace lucene::util::fst {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

BytesRefFSTEnum::BytesRefFSTEnum(FST& fst)
    : FSTEnum(fst),
      current_(10),     // initial capacity 10, matching Java
      target_() {
  // Java sets current.offset = 1 so that bytes[upto] maps to depth upto_.
  // We replicate this by reserving bytes[0] as unused padding and starting
  // all label writes at index upto_ (1-based).
  // result_.input is a BytesRef that shares current_'s data.
  result_.input = current_;
  result_.input.offset = 1;
}

// ---------------------------------------------------------------------------
// Public navigation API
// ---------------------------------------------------------------------------

BytesRefFSTEnum::InputOutput* BytesRefFSTEnum::current() {
  return setResult();
}

BytesRefFSTEnum::InputOutput* BytesRefFSTEnum::next() {
  doNext();
  return setResult();
}

BytesRefFSTEnum::InputOutput* BytesRefFSTEnum::seekCeil(const lucene::BytesRef& target) {
  target_       = target;
  targetLength_ = static_cast<int>(target.length);
  doSeekCeil();
  return setResult();
}

BytesRefFSTEnum::InputOutput* BytesRefFSTEnum::seekExact(const lucene::BytesRef& target) {
  target_       = target;
  targetLength_ = static_cast<int>(target.length);
  if (doSeekExact()) {
    assert(upto_ == 1 + static_cast<int>(target.length));
    return setResult();
  }
  return nullptr;
}

BytesRefFSTEnum::InputOutput* BytesRefFSTEnum::seekFloor(const lucene::BytesRef& target) {
  target_       = target;
  targetLength_ = static_cast<int>(target.length);
  doSeekFloor();
  return setResult();
}

// ---------------------------------------------------------------------------
// FSTEnum abstract hooks
// ---------------------------------------------------------------------------

int BytesRefFSTEnum::getTargetLabel() {
  // upto_ - 1 == target_.length means we're past the end byte: return END_LABEL.
  if (upto_ - 1 == static_cast<int>(target_.length)) {
    return FST::END_LABEL;
  }
  // target_.offset + (upto_ - 1) is the byte at depth upto_.
  return static_cast<uint8_t>(target_.bytes[target_.offset + upto_ - 1]);
}

int BytesRefFSTEnum::getCurrentLabel() {
  // current_.offset is fixed at 1; depth upto_ is stored at current_.bytes[upto_].
  return static_cast<uint8_t>(current_.bytes[upto_]);
}

void BytesRefFSTEnum::setCurrentLabel(int label) {
  // Ensure capacity (grow() is called by incr() before setCurrentLabel).
  current_.bytes[upto_] = static_cast<uint8_t>(label);
}

void BytesRefFSTEnum::grow() {
  // Grow current_.bytes to hold at least upto_ + 1 bytes.
  // We check against the actual vector capacity (bytes.size()), NOT current_.length
  // (which is the logical output length, set only in setResult()).
  if (current_.bytes.size() <= static_cast<size_t>(upto_)) {
    // Grow ~2x or to upto_+1, whichever is larger.
    size_t newCap = static_cast<size_t>(upto_) + 1;
    if (newCap < current_.bytes.size() * 2) {
      newCap = current_.bytes.size() * 2;
    }
    current_.bytes.resize(newCap, 0);
  }
}

// ---------------------------------------------------------------------------
// setResult — package current traversal state into result_
// ---------------------------------------------------------------------------

BytesRefFSTEnum::InputOutput* BytesRefFSTEnum::setResult() {
  if (upto_ == 0) {
    return nullptr;
  }
  // input length = upto_ - 1 (excludes the virtual END_LABEL level).
  result_.input.bytes  = current_.bytes;
  result_.input.offset = 1;
  result_.input.length = static_cast<size_t>(upto_ - 1);
  // output is the accumulated FST output at the final level.
  result_.output = output_[static_cast<size_t>(upto_)];
  return &result_;
}

}  // namespace lucene::util::fst
