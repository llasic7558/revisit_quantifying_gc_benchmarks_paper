#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/BytesRefFSTEnum.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// READ-SIDE ONLY.  Enumerates all (BytesRef input, BytesRef output) pairs in
// a BytesRef-output FST.  Thin wrapper over FSTEnum.

#include "FSTEnum.hpp"
#include "../../BytesRef.hpp"

#include <cstdint>

namespace lucene::util::fst {

/**
 * Enumerates all input (BytesRef) + output pairs in a BytesRef-output FST.
 *
 * Java: BytesRefFSTEnum<T> — specialised here for output type = BytesRef.
 *
 * @lucene.experimental
 */
class BytesRefFSTEnum final : public FSTEnum {
 public:
  /** Holds a single input (BytesRef) + output (BytesRef) pair. */
  struct InputOutput {
    lucene::BytesRef input;
    lucene::BytesRef output;
  };

  explicit BytesRefFSTEnum(FST& fst);

  /** Returns the current (input, output) pair, or nullptr if before first / after last. */
  InputOutput* current();

  /** Advances to the next term. Returns InputOutput* or nullptr at end. */
  InputOutput* next();

  /** Seeks to the smallest term >= target. Returns InputOutput* or nullptr at end. */
  InputOutput* seekCeil(const lucene::BytesRef& target);

  /**
   * Seeks to exactly target. Returns InputOutput* if found, nullptr otherwise.
   * Faster than seekCeil/seekFloor because it short-circuits on mismatch.
   */
  InputOutput* seekExact(const lucene::BytesRef& target);

  /** Seeks to the largest term <= target. Returns InputOutput* or nullptr at end. */
  InputOutput* seekFloor(const lucene::BytesRef& target);

 protected:
  // FSTEnum abstract hooks ----------------------------------------------------

  int  getTargetLabel()           override;
  int  getCurrentLabel()          override;
  void setCurrentLabel(int label) override;
  void grow()                     override;

 private:
  // Per-traversal state.  current_.bytes[0] is unused (offset_ fixed at 1 so
  // that current_.bytes[upto_] corresponds to depth upto_ — matching Java).
  lucene::BytesRef current_;

  // The target set by seekCeil / seekFloor / seekExact.
  lucene::BytesRef target_;

  // Result struct whose .input is an alias into current_.
  InputOutput result_;

  // Update result_ from current traversal state. Returns &result_ or nullptr.
  InputOutput* setResult();
};

}  // namespace lucene::util::fst
