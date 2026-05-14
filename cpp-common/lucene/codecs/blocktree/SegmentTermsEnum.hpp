#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Iterates through terms in a single field's block-tree.  Descends an FST
// index to locate the target block, then scans suffix bytes within the block.
//
// Implements:
//   next()          — advance to next term
//   seekExact()     — return true if term exists
//   seekCeil()      — advance to first term >= target
//   term()          — current term
//   docFreq()       — current doc frequency
//   totalTermFreq() — current total term frequency
//   postings()      — delegate to Lucene90PostingsReader
//   impacts()       — delegate to Lucene90PostingsReader
//
// Deferred (TODO Task 24): seekFloor, ord, intersect, computeBlockStats.
//
// Phase 2 Task 18.

#include <cstdint>
#include <memory>
#include <vector>

#include "../../BytesRef.hpp"
#include "../../index/TermsEnum.hpp"
#include "../../store/ByteArrayDataInput.hpp"
#include "../../store/IndexInput.hpp"
#include "../../util/fst/FST.hpp"
#include "../BlockTermState.hpp"
#include "SegmentTermsEnumFrame.hpp"

namespace lucene::codecs::blocktree {

// Forward declarations
class FieldReader;

/**
 * Iterates through terms in this field by descending the FST + reading
 * per-block suffix bytes from the .tim file.
 *
 * Java equivalent: SegmentTermsEnum (package-private, extends BaseTermsEnum)
 */
class SegmentTermsEnum : public lucene::index::TermsEnum {
 public:
  // -------------------------------------------------------------------------
  // Constructor
  // -------------------------------------------------------------------------

  explicit SegmentTermsEnum(FieldReader* fr);

  ~SegmentTermsEnum() override = default;

  // -------------------------------------------------------------------------
  // TermsEnum interface
  // -------------------------------------------------------------------------

  bool seekExact(const lucene::BytesRef& target) override;

  lucene::index::SeekStatus seekCeil(const lucene::BytesRef& target) override;

  void seekExact(const lucene::BytesRef& target,
                 const lucene::codecs::BlockTermState& otherState) override;

  void seekExact(int64_t ord) override;
  int64_t ord() const override;

  const lucene::BytesRef* next() override;
  const lucene::BytesRef* term() const override;

  int32_t docFreq() override;
  int64_t totalTermFreq() override;

  std::unique_ptr<lucene::index::PostingsEnum> postings(
      lucene::index::PostingsEnum* reuse, int flags) override;

  std::unique_ptr<lucene::index::PostingsEnum> impacts(int flags) override;

  std::unique_ptr<lucene::codecs::BlockTermState> termState() override;

  // -------------------------------------------------------------------------
  // Package-visible state (accessed by SegmentTermsEnumFrame)
  // -------------------------------------------------------------------------

  /** Lazily-cloned handle on .tim (terms data). Null until first loadBlock(). */
  std::shared_ptr<lucene::store::IndexInput> in_;

  /** Lazy-init: clone termsIn on first use. */
  void initIndexInput();

  /** The FieldReader that owns this enum. */
  FieldReader* fr;

  /** Stack of frames (expanded on demand). */
  std::vector<std::unique_ptr<SegmentTermsEnumFrame>> stack;

  /** Static frame used for seek-by-term-state (never pushed/popped). */
  std::unique_ptr<SegmentTermsEnumFrame> staticFrame;

  /** Current active frame. Non-owning — points into stack[] or staticFrame. */
  SegmentTermsEnumFrame* currentFrame{nullptr};

  /** True when the current term actually exists in the index (not a sub-block). */
  bool termExists{false};

  // -------------------------------------------------------------------------
  // Term builder
  // -------------------------------------------------------------------------

  // The current term bytes (built up as we descend).
  // Java: BytesRefBuilder — we use a resizable vector + length.
  std::vector<uint8_t> termBytes_;   // raw storage
  int termLength_{0};                // valid bytes in termBytes_

  /** Access the current term as a BytesRef (valid until next mutation). */
  const lucene::BytesRef& termGet() const;

  /** Grow termBytes_ to at least `capacity`. */
  void termGrow(int capacity);

  /** Set the termBytes_ length.  Caller must have grown if needed. */
  void termSetLength(int length);

  /** Set a single byte at position `pos`. */
  void termSetByteAt(int pos, uint8_t b);

  /** Return the byte at position `pos`. */
  uint8_t termByteAt(int pos) const;

  /** Copy `source` into termBytes_, resetting length. */
  void termCopyBytes(const lucene::BytesRef& source);

  /** Reset term to empty. */
  void termClear();

  // -------------------------------------------------------------------------
  // Internal helpers
  // -------------------------------------------------------------------------

  /** Temporary scratch reader for decoding FST output bytes. */
  lucene::store::ByteArrayDataInput scratchReader_;

  /** How much of the current term came from the index (valid index prefix). */
  int validIndexPrefix_{0};

  /** EOF flag — set when next() exhausts all terms. */
  bool eof_{false};

  /** Used to detect whether we need to rewind frames during seek. */
  int targetBeforeCurrentLength_{0};

  /** FST reader (backed by the FST's byte store). */
  std::unique_ptr<lucene::util::fst::BytesReader> fstReader_;

  /** Arc trace from root to current frame (expanded on demand). */
  std::vector<lucene::util::fst::FST::Arc> arcs_;

  // Frame management
  SegmentTermsEnumFrame* getFrame(int ord);
  lucene::util::fst::FST::Arc* getArc(int ord);

  // Push a frame reached via a FST arc + output bytes
  SegmentTermsEnumFrame* pushFrame(lucene::util::fst::FST::Arc* arc,
                                   const lucene::BytesRef& frameData,
                                   int length);

  // Push a frame at a known file pointer
  SegmentTermsEnumFrame* pushFrame(lucene::util::fst::FST::Arc* arc,
                                   int64_t fp, int length);

 private:
  /** Mutable BytesRef used as the return value of term(). */
  mutable lucene::BytesRef termRef_;

  // Convenience: FST_OUTPUTS and NO_OUTPUT helpers
  static lucene::BytesRef fstOutputsAdd(const lucene::BytesRef& a,
                                        const lucene::BytesRef& b);
  static bool isNoOutput(const lucene::BytesRef& output);
};

}  // namespace lucene::codecs::blocktree
