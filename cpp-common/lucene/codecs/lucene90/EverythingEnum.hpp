#pragma once

// Mirrors the inner class Lucene90PostingsReader.EverythingEnum from
// Apache Lucene 9.7.0.
//
// Iterates doc ids, frequencies, positions, offsets and payloads.
// Reads 128-int blocks via PForUtil.
// Skip acceleration via Lucene90SkipReader.
//
// Phase 2 Task 15.

#include <cstdint>
#include <memory>
#include <vector>

#include "../../index/PostingsEnum.hpp"
#include "../../BytesRef.hpp"
#include "ForUtil.hpp"
#include "Lucene90SkipReader.hpp"
#include "PForUtil.hpp"

namespace lucene::store {
class IndexInput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
}  // namespace lucene::index

namespace lucene::codecs::lucene90 {

struct IntBlockTermState;

/**
 * PostingsEnum that reads doc ids, term frequencies, positions, offsets and
 * payloads from the .doc / .pos / .pay block streams.
 *
 * Lifecycle:
 *   1. Construct once per FieldInfo.
 *   2. Call reset() for each term.
 *   3. Call nextDoc() / advance() to advance document-wise.
 *   4. Call nextPosition() (up to freq() times) for each doc.
 */
class EverythingEnum : public ::lucene::index::PostingsEnum {
 public:
  /**
   * @param fieldInfo  field being searched
   * @param startDocIn shared .doc IndexInput from Lucene90PostingsReader
   * @param posInShared shared .pos IndexInput (cloned lazily)
   * @param payInShared shared .pay IndexInput (may be nullptr; cloned lazily)
   */
  EverythingEnum(const ::lucene::index::FieldInfo& fieldInfo,
                 std::shared_ptr<::lucene::store::IndexInput> startDocIn,
                 std::shared_ptr<::lucene::store::IndexInput> posInShared,
                 std::shared_ptr<::lucene::store::IndexInput> payInShared);

  ~EverythingEnum() override = default;

  // -------------------------------------------------------------------------
  // Reuse check
  // -------------------------------------------------------------------------

  bool canReuse(const ::lucene::store::IndexInput* docIn,
                const ::lucene::index::FieldInfo& fieldInfo) const;

  // -------------------------------------------------------------------------
  // Reset for a new term
  // -------------------------------------------------------------------------

  EverythingEnum* reset(const IntBlockTermState& termState, int flags);

  // -------------------------------------------------------------------------
  // DocIdSetIterator interface
  // -------------------------------------------------------------------------

  int     docID() const override;
  int     nextDoc() override;
  int     advance(int target) override;
  int64_t cost() const override;

  // -------------------------------------------------------------------------
  // PostingsEnum interface
  // -------------------------------------------------------------------------

  int  freq() const override;
  int  nextPosition() override;
  int  startOffset() const override;
  int  endOffset() const override;
  const ::lucene::BytesRef* getPayload() const override;

 private:
  // -----------------------------------------------------------------------
  // Internal helpers
  // -----------------------------------------------------------------------

  void refillDocs();
  void refillPositions();
  void skipPositions();

  // -----------------------------------------------------------------------
  // Members
  // -----------------------------------------------------------------------

  ForUtil  forUtil_;
  PForUtil pforUtil_;

  // Doc / freq buffers
  int64_t docBuffer_[129];    // BLOCK_SIZE+1 (last = NO_MORE_DOCS sentinel)
  int64_t freqBuffer_[129];   // BLOCK_SIZE+1 (extra slot for singleton case)

  // Position buffer
  int64_t posDeltaBuffer_[128]; // BLOCK_SIZE

  // Optional payload / offset buffers (allocated only when needed)
  std::vector<int64_t> payloadLengthBuffer_;
  std::vector<int64_t> offsetStartDeltaBuffer_;
  std::vector<int64_t> offsetLengthBuffer_;

  std::vector<uint8_t> payloadBytes_;
  int payloadByteUpto_{0};
  int payloadLength_{0};

  int lastStartOffset_{0};
  int startOffset_{-1};
  int endOffset_{-1};

  int docBufferUpto_{0};
  int posBufferUpto_{0};

  std::unique_ptr<Lucene90SkipReader> skipper_;
  bool skipped_{false};

  // Shared IndexInput for doc block.
  std::shared_ptr<::lucene::store::IndexInput> startDocIn_;
  // Our private clone for doc (nullptr until first reset with docFreq > 1).
  std::shared_ptr<::lucene::store::IndexInput> docIn_;
  // Clones of .pos and .pay (eagerly cloned in ctor).
  std::shared_ptr<::lucene::store::IndexInput> posIn_;
  std::shared_ptr<::lucene::store::IndexInput> payIn_;

  // Payload BytesRef (references into payloadBytes_ vector).
  ::lucene::BytesRef payload_;

  // Field-level flags (set in ctor, never change).
  bool indexHasOffsets_{false};
  bool indexHasPayloads_{false};

  // Per-term state.
  int     docFreq_{0};
  int64_t totalTermFreq_{0};
  int     blockUpto_{0};
  int     doc_{-1};
  int64_t accum_{0};
  int     freq_{0};
  int     position_{0};

  int     posPendingCount_{0};
  int64_t posPendingFP_{-1};
  int64_t payPendingFP_{-1};

  int64_t docTermStartFP_{0};
  int64_t posTermStartFP_{0};
  int64_t payTermStartFP_{0};
  int64_t lastPosBlockFP_{-1};

  int64_t skipOffset_{-1};
  int     nextSkipDoc_{0};

  bool needsOffsets_{false};
  bool needsPayloads_{false};
  int  singletonDocID_{-1};
};

}  // namespace lucene::codecs::lucene90
