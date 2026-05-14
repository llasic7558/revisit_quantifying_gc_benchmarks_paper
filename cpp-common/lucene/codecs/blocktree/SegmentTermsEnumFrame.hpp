#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// One entry in the block-stack during recursive descent of a BlockTree field.
// Holds all per-block state: suffix bytes, stats bytes, metadata bytes,
// floor-block data, and the arc trace from the FST index.
//
// Phase 2 Task 18.

#include <cstdint>
#include <memory>
#include <vector>

#include "../../BytesRef.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../index/TermsEnum.hpp"
#include "../../store/ByteArrayDataInput.hpp"
#include "../../util/fst/FST.hpp"
#include "../BlockTermState.hpp"
#include "CompressionAlgorithm.hpp"

namespace lucene::codecs::blocktree {

// Forward declarations
class SegmentTermsEnum;

/**
 * One frame in the SegmentTermsEnum block stack.
 *
 * Java equivalent: SegmentTermsEnumFrame (package-private inner of SegmentTermsEnum).
 */
class SegmentTermsEnumFrame {
 public:
  // Our index in stack[]:
  const int ord;

  bool hasTerms{false};
  bool hasTermsOrig{false};
  bool isFloor{false};

  // FST arc associated with this frame (may be nullptr for "next" frames)
  lucene::util::fst::FST::Arc arc;
  bool hasArc{false};  // true when arc is valid (Java used null check)

  // File pointer where this block was loaded from
  int64_t fp{0};
  int64_t fpOrig{0};
  int64_t fpEnd{0};
  int64_t totalSuffixBytes{0};

  // suffix bytes buffer
  std::vector<uint8_t> suffixBytes;
  lucene::store::ByteArrayDataInput suffixesReader;

  std::vector<uint8_t> suffixLengthBytes;
  lucene::store::ByteArrayDataInput suffixLengthsReader;

  std::vector<uint8_t> statBytes;
  int statsSingletonRunLength{0};
  lucene::store::ByteArrayDataInput statsReader;

  std::vector<uint8_t> floorData;
  lucene::store::ByteArrayDataInput floorDataReader;

  // Length of prefix shared by all terms in this block
  int prefix{0};

  // Number of entries (term or sub-block) in this block
  int entCount{0};

  // Which term to read next, or -1 if the block isn't loaded yet
  int nextEnt{-1};

  // True if this block is either not a floor block, or it's the last
  // sub-block of a floor block
  bool isLastInFloor{false};

  // True if all entries are terms (leaf block — no sub-blocks)
  bool isLeafBlock{false};

  int64_t lastSubFP{-1};

  int nextFloorLabel{0};
  int numFollowFloorBlocks{0};

  // Next term to decode metaData (lazily decoded)
  int metaDataUpto{0};

  // Per-term state (populated by decodeMetaData)
  std::unique_ptr<lucene::codecs::BlockTermState> state;

  // metadata buffer
  std::vector<uint8_t> bytes;
  lucene::store::ByteArrayDataInput bytesReader;

  // Suffix scan state (set as side-effects of scanToTerm*)
  int startBytePos{0};
  int suffix{0};
  int64_t subCode{0};

  CompressionAlgorithm compressionAlg{CompressionAlgorithm::NO_COMPRESSION};

  // -------------------------------------------------------------------------
  // Constructor
  // -------------------------------------------------------------------------

  SegmentTermsEnumFrame(SegmentTermsEnum* ste, int ord);

  // -------------------------------------------------------------------------
  // Floor data
  // -------------------------------------------------------------------------

  /** Parse floor data from the FST output bytes. */
  void setFloorData(lucene::store::ByteArrayDataInput& in,
                    const lucene::BytesRef& source);

  // -------------------------------------------------------------------------
  // Block state
  // -------------------------------------------------------------------------

  /** Number of terms accumulated in this block. */
  int getTermBlockOrd() const;

  /** Load next floor sub-block (when nextEnt == entCount and not isLastInFloor). */
  void loadNextFloorBlock();

  /**
   * Decode next block header from ste.in into this frame.
   * Populates suffix/stats/meta bytes, resets readers.
   */
  void loadBlock();

  /** Rewind this frame back to the start of fpOrig. */
  void rewind();

  // -------------------------------------------------------------------------
  // Entry iteration (called by SegmentTermsEnum::next())
  // -------------------------------------------------------------------------

  /** Advance to the next entry; returns true if it is a sub-block. */
  bool next();

  /** Advance when isLeafBlock (no sub-block entries). */
  void nextLeaf();

  /** Advance when not isLeafBlock; returns true for sub-block entries. */
  bool nextNonLeaf();

  // -------------------------------------------------------------------------
  // Floor navigation (called by seek*())
  // -------------------------------------------------------------------------

  /**
   * Advance fp to the floor sub-block whose label range covers target's
   * prefix byte at position `prefix`.  No-op if not a floor block or
   * target is already covered by the current sub-block.
   */
  void scanToFloorFrame(const lucene::BytesRef& target);

  // -------------------------------------------------------------------------
  // Metadata decode
  // -------------------------------------------------------------------------

  /** Lazily decode term stats + postings metadata up to the current term. */
  void decodeMetaData();

  // -------------------------------------------------------------------------
  // Sub-block scan (called by next() during pop)
  // -------------------------------------------------------------------------

  /**
   * Scan forward in the current block until we find the sub-block with
   * file-pointer subFP.  Sets lastSubFP.
   */
  void scanToSubBlock(int64_t subFP);

  // -------------------------------------------------------------------------
  // Term scan (called by seek*())
  // -------------------------------------------------------------------------

  /** Scan this block for the target term; returns FOUND/NOT_FOUND/END. */
  lucene::index::SeekStatus scanToTerm(const lucene::BytesRef& target, bool exactOnly);

  /** Leaf-block variant. */
  lucene::index::SeekStatus scanToTermLeaf(const lucene::BytesRef& target, bool exactOnly);

  /** Non-leaf-block variant. */
  lucene::index::SeekStatus scanToTermNonLeaf(const lucene::BytesRef& target, bool exactOnly);

 private:
  /** Owning SegmentTermsEnum (non-owning raw pointer — lifetime guaranteed by owner). */
  SegmentTermsEnum* ste_;

  /** Copy suffix bytes into ste.term at [prefix .. prefix+suffix). */
  void fillTerm();

  /** Assert that the current term bytes[0..prefix) match target. */
  bool prefixMatches(const lucene::BytesRef& target) const;
};

}  // namespace lucene::codecs::blocktree
