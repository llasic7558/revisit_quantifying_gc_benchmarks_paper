// Ported from Lucene 9.7.0 Lucene90SkipReader.java (Phase 2 Task 13)
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../MultiLevelSkipListReader.hpp"
#include "../../store/IndexInput.hpp"

namespace lucene::codecs::lucene90 {

/**
 * Implements the skip list reader for the Lucene90 block postings format.
 *
 * Extends MultiLevelSkipListReader with storage for doc/pos/pay file pointers
 * and associated buffer positions that are updated at each skip boundary.
 *
 * Note on df trimming: Lucene90's skip points are placed at block boundaries
 * BEFORE the last block, so df must be trimmed via trim() before passing to
 * the base class to avoid reading a non-existent skip point.
 */
class Lucene90SkipReader : public lucene::codecs::MultiLevelSkipListReader {
 public:
  Lucene90SkipReader(std::shared_ptr<lucene::store::IndexInput> skipStream,
                     int maxSkipLevels,
                     bool hasPos,
                     bool hasOffsets,
                     bool hasPayloads);

  /**
   * Initialize for a new term.
   *
   * @param skipPointer    file pointer to the start of the skip data
   * @param docBasePointer file pointer to start of doc block
   * @param posBasePointer file pointer to start of pos block (0 if !hasPos)
   * @param payBasePointer file pointer to start of pay block (0 if !hasPay)
   * @param df             document frequency of the term
   */
  void init(int64_t skipPointer,
            int64_t docBasePointer,
            int64_t posBasePointer,
            int64_t payBasePointer,
            int df);

  /** File pointer into the doc block for the last skipped position. */
  int64_t getDocPointer() const { return lastDocPointer_; }

  /** File pointer into the pos block for the last skipped position. */
  int64_t getPosPointer() const { return lastPosPointer_; }

  /** Position within the current pos block for the last skipped position. */
  int getPosBufferUpto() const { return lastPosBufferUpto_; }

  /** File pointer into the pay block for the last skipped position. */
  int64_t getPayPointer() const { return lastPayPointer_; }

  /** Payload byte offset within the current pay block. */
  int getPayloadByteUpto() const { return lastPayloadByteUpto_; }

  /** The doc id of the next skip point at level 0 (look-ahead). */
  int getNextSkipDoc() const { return skipDoc_[0]; }

 protected:
  void seekChild(int level) override;
  void setLastSkipData(int level) override;
  int readSkipData(int level, lucene::store::IndexInput& skipStream) override;

  /** Called by readSkipData to consume the per-block impacts bytes. */
  virtual void readImpacts(int level, lucene::store::IndexInput& skipStream);

  /** Trim df so we don't try to read a non-existent trailing skip point. */
  int trim(int df) const;

 private:
  // Per-level accumulators
  std::vector<int64_t> docPointer_;
  std::vector<int64_t> posPointer_;      // nullptr-equivalent when !hasPos
  std::vector<int64_t> payPointer_;      // nullptr-equivalent when !hasPay
  std::vector<int>     posBufferUpto_;
  std::vector<int>     payloadByteUpto_; // nullptr-equivalent when !hasPayloads

  // Last seen values (exposed via getters)
  int64_t lastDocPointer_;
  int64_t lastPosPointer_;
  int64_t lastPayPointer_;
  int     lastPosBufferUpto_;
  int     lastPayloadByteUpto_;

  bool hasPos_;
  bool hasPay_;
  bool hasPayloads_;
};

}  // namespace lucene::codecs::lucene90
