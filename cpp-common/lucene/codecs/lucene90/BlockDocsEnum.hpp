#pragma once

// Mirrors the inner class Lucene90PostingsReader.BlockDocsEnum from
// Apache Lucene 9.7.0.
//
// Iterates doc ids (and optionally term frequencies) without positions,
// offsets, or payloads.  Reads 128-int blocks via PForUtil.
// Skip acceleration via Lucene90SkipReader.
//
// Phase 2 Task 15.

#include <cstdint>
#include <memory>

#include "../../index/PostingsEnum.hpp"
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
 * PostingsEnum implementation that reads doc ids and (optionally) frequencies
 * from the .doc block stream.  No position / offset / payload data.
 *
 * Lifecycle:
 *   1. Construct once per FieldInfo.
 *   2. Call reset() for each term.
 *   3. Call nextDoc() / advance() to iterate.
 */
class BlockDocsEnum : public ::lucene::index::PostingsEnum {
 public:
  /**
   * @param fieldInfo      field being searched (determines which optional data
   *                       streams are present)
   * @param startDocIn     the shared .doc IndexInput from Lucene90PostingsReader
   */
  BlockDocsEnum(const ::lucene::index::FieldInfo& fieldInfo,
                std::shared_ptr<::lucene::store::IndexInput> startDocIn);

  ~BlockDocsEnum() override = default;

  // -------------------------------------------------------------------------
  // Reuse check — mirrors Java canReuse()
  // -------------------------------------------------------------------------

  /**
   * Returns true if this instance can be re-used for the given docIn and
   * fieldInfo (same IndexOptions + payload flag as when constructed).
   */
  bool canReuse(const ::lucene::store::IndexInput* docIn,
                const ::lucene::index::FieldInfo& fieldInfo) const;

  // -------------------------------------------------------------------------
  // Reset for a new term
  // -------------------------------------------------------------------------

  /**
   * Initialise iteration for the given term state.
   * Returns *this so callers can write: return docsEnum.reset(state, flags);
   */
  BlockDocsEnum* reset(const IntBlockTermState& termState, int flags);

  // -------------------------------------------------------------------------
  // DocIdSetIterator interface
  // -------------------------------------------------------------------------

  int  docID() const override;
  int  nextDoc() override;
  int  advance(int target) override;
  int64_t cost() const override;

  // -------------------------------------------------------------------------
  // PostingsEnum interface (positions / offsets / payloads not supported here)
  // -------------------------------------------------------------------------

  int  freq() const override;
  int  nextPosition() override;          // returns -1
  int  startOffset() const override;    // returns -1
  int  endOffset() const override;      // returns -1
  const ::lucene::BytesRef* getPayload() const override;  // returns nullptr

 private:
  // -----------------------------------------------------------------------
  // Internal helpers
  // -----------------------------------------------------------------------

  void refillDocs();

  // -----------------------------------------------------------------------
  // Members
  // -----------------------------------------------------------------------

  ForUtil  forUtil_;
  PForUtil pforUtil_;

  // Buffer for doc deltas (length BLOCK_SIZE+1; last slot = NO_MORE_DOCS sentinel).
  int64_t docBuffer_[129];   // BLOCK_SIZE+1
  int64_t freqBuffer_[128];  // BLOCK_SIZE

  int docBufferUpto_{0};

  std::unique_ptr<Lucene90SkipReader> skipper_;
  bool skipped_{false};

  // The .doc IndexInput shared by all enums from the same reader.
  // We clone it lazily when docFreq > 1.
  std::shared_ptr<::lucene::store::IndexInput> startDocIn_;
  // Our private clone (nullptr until first reset with docFreq > 1).
  std::shared_ptr<::lucene::store::IndexInput> docIn_;

  // Field-level flags (set in ctor, never change).
  bool indexHasFreq_;
  bool indexHasPos_;
  bool indexHasOffsets_;
  bool indexHasPayloads_;

  // Per-term state.
  int     docFreq_{0};
  int64_t totalTermFreq_{0};
  int     blockUpto_{0};   // docs in or before the current block
  int     doc_{-1};
  int64_t accum_{0};

  int64_t docTermStartFP_{0};
  int64_t skipOffset_{-1};
  int     nextSkipDoc_{0};

  bool needsFreq_{false};
  bool isFreqsRead_{true};
  int  singletonDocID_{-1};
};

}  // namespace lucene::codecs::lucene90
