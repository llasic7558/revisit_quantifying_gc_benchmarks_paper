// Ported from Lucene 9.7.0 Lucene90SkipWriter.java (Phase 4 Task 5)
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../MultiLevelSkipListWriter.hpp"

// Forward declarations
namespace lucene::store {
class IndexOutput;
class DataOutput;
}  // namespace lucene::store

namespace lucene::codecs::lucene90 {

/**
 * Writes skip lists with multiple levels for the Lucene90 block postings format.
 *
 * Mirrors org.apache.lucene.codecs.lucene90.Lucene90SkipWriter.
 *
 * Per skip entry at level 0:
 *   vint  docDelta               (doc id delta from previous skip entry)
 *   vlong docPointerDelta        (delta in the .doc file)
 *   [vlong posPointerDelta]      (if fieldHasPositions)
 *   [vint  posBufferUpto]        (if fieldHasPositions)
 *   [vint  payloadByteUpto]      (if fieldHasPayloads)
 *   [vlong payPointerDelta]      (if fieldHasOffsets || fieldHasPayloads)
 *   vint   impactsLen            (length of impacts blob; 0 in simplified mode)
 *   bytes  impacts[impactsLen]   (competitive freq/norm pairs)
 *
 * Higher-level entries additionally contain a child pointer (vlong) appended
 * by the base class MultiLevelSkipListWriter::bufferSkip().
 *
 * @lucene.experimental
 */
class Lucene90SkipWriter : public lucene::codecs::MultiLevelSkipListWriter {
 public:
  /**
   * Construct a skip writer.
   *
   * @param maxSkipLevels  maximum number of skip levels
   * @param blockSize      BLOCK_SIZE — skip interval at level 0
   * @param docCount       document frequency for this term
   * @param docOut         IndexOutput for the .doc file (must not be null)
   * @param posOut         IndexOutput for the .pos file (may be null)
   * @param payOut         IndexOutput for the .pay file (may be null)
   */
  Lucene90SkipWriter(int32_t maxSkipLevels,
                     int32_t blockSize,
                     int32_t docCount,
                     lucene::store::IndexOutput* docOut,
                     lucene::store::IndexOutput* posOut,
                     lucene::store::IndexOutput* payOut);

  /**
   * Configure which optional streams are present for the current field.
   * Must be called before the first bufferSkip() for each field.
   */
  void setField(bool fieldHasPositions,
                bool fieldHasOffsets,
                bool fieldHasPayloads);

  /**
   * Reset state for a new term.
   *
   * Saves the current file-pointer snapshots lazily — actual buffer reset is
   * deferred until the first bufferSkip() call on the new term.
   */
  void resetSkip() override;

  /**
   * Buffer skip data for the current block.
   *
   * @param doc            last doc id in the completed block (exclusive end)
   * @param numDocs        total docs processed so far (must be a multiple of blockSize)
   * @param docFP          current file pointer in the .doc file (ignored — uses docOut directly)
   * @param posFP          current file pointer in the .pos file
   * @param posBufferUpto  position-buffer offset within the current pos block
   * @param payloadByteUpto  payload byte offset within the current pay block
   * @param payFP          current file pointer in the .pay file
   */
  void bufferSkip(int32_t doc,
                  int32_t numDocs,
                  int64_t docFP,
                  int64_t posFP,
                  int32_t posBufferUpto,
                  int32_t payloadByteUpto,
                  int64_t payFP);

  /**
   * Flush all buffered skip data to output.
   *
   * @param output  the IndexOutput to write to
   * @return file pointer of the start of the skip data
   */
  int64_t writeSkip(lucene::store::IndexOutput& output);

 protected:
  void writeSkipData(int32_t level, lucene::store::DataOutput& skipBuffer) override;

 private:
  // Per-level last-seen delta accumulators
  std::vector<int32_t> lastSkipDoc_;
  std::vector<int64_t> lastSkipDocPointer_;
  std::vector<int64_t> lastSkipPosPointer_;
  std::vector<int64_t> lastSkipPayPointer_;
  std::vector<int32_t> lastPayloadByteUpto_;

  // Output streams (non-owning — caller manages lifetime)
  lucene::store::IndexOutput* docOut_;
  lucene::store::IndexOutput* posOut_;
  lucene::store::IndexOutput* payOut_;

  // Current values to be encoded
  int32_t curDoc_;
  int64_t curDocPointer_;
  int64_t curPosPointer_;
  int64_t curPayPointer_;
  int32_t curPosBufferUpto_;
  int32_t curPayloadByteUpto_;

  bool fieldHasPositions_;
  bool fieldHasOffsets_;
  bool fieldHasPayloads_;

  // Lazy-init: file-pointer snapshots saved by resetSkip(),
  // applied on first bufferSkip() of each term.
  bool   initialized_;
  int64_t lastDocFP_;
  int64_t lastPosFP_;
  int64_t lastPayFP_;

  /** Called on first bufferSkip() to flush lazy-reset state. */
  void initSkip();
};

}  // namespace lucene::codecs::lucene90
