#pragma once

// Mirrors Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.Lucene90PostingsWriter
//
// Concrete PushPostingsWriterBase that writes .doc / .pos / .pay files using
// 128-doc packed blocks (ForUtil / PForUtil) with a multi-level skip list.
//
// Phase 4 Task 6.

#include <cstdint>
#include <memory>
#include <vector>

#include "../PushPostingsWriterBase.hpp"
#include "ForUtil.hpp"
#include "PForUtil.hpp"

// Forward declarations
namespace lucene::store {
class IndexOutput;
class DataOutput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
class NumericDocValues;
}  // namespace lucene::index

namespace lucene::codecs {
class BlockTermState;
struct SegmentWriteState;
}  // namespace lucene::codecs

namespace lucene {
class BytesRef;
}  // namespace lucene

namespace lucene::codecs::lucene90 {

class Lucene90SkipWriter;

/**
 * Writes postings (doc ids, frequencies, positions, payloads, offsets)
 * in the Lucene90 packed-integer block format.
 *
 * Block encoding:
 *   - 128 docs fill a PForUtil-compressed block in the .doc file.
 *   - 128 positions fill a PForUtil-compressed block in the .pos file.
 *   - Tail docs/positions are vInt-encoded directly.
 *
 * Terms with docFreq == 1 are "singletons": the doc id is inlined into
 * the term dictionary rather than stored in the .doc file.
 *
 * @lucene.experimental
 */
class Lucene90PostingsWriter : public lucene::codecs::PushPostingsWriterBase {
 public:
  /**
   * Opens .doc (always), .pos (when fieldInfos.hasProx()), and .pay (when
   * fieldInfos.hasPayloads() || fieldInfos.hasOffsets()) files and writes
   * their codec headers.
   *
   * @throws lucene::IOException on I/O error
   */
  explicit Lucene90PostingsWriter(lucene::codecs::SegmentWriteState& state);

  ~Lucene90PostingsWriter() override;

  // -------------------------------------------------------------------------
  // PostingsWriterBase interface
  // -------------------------------------------------------------------------

  /**
   * Write the TERMS_CODEC header + BLOCK_SIZE vInt to termsOut.
   * Called once by BlockTreeTermsWriter before writing any terms.
   */
  void init(lucene::store::IndexOutput& termsOut,
            const lucene::codecs::SegmentWriteState& state) override;

  /**
   * Called at the start of each new field.
   * Returns the number of skip levels to use (mirrors Java's int return).
   */
  void setField(const lucene::index::FieldInfo& fieldInfo) override;

  /**
   * Start a new term.  A matching finishTerm() is only called if the term
   * has at least one document.
   *
   * @param norms  optional norms provider (nullptr if field has no norms)
   */
  void startTerm(lucene::index::NumericDocValues* norms) override;

  /**
   * Start a new document within the current term.
   *
   * @param docID        document id (must be non-decreasing)
   * @param termDocFreq  per-doc frequency; -1 when freqs are not indexed
   */
  void startDoc(int docID, int termDocFreq) override;

  /**
   * Add one position (and optional payload / offsets) for the current doc.
   *
   * @param position     position within the document (>= 0)
   * @param payload      optional payload bytes (nullptr or empty = no payload)
   * @param startOffset  character start offset (-1 if offsets not indexed)
   * @param endOffset    character end offset   (-1 if offsets not indexed)
   */
  void addPosition(int position,
                   const lucene::BytesRef* payload,
                   int startOffset,
                   int endOffset) override;

  /** Called when all positions/payloads for the current doc are done. */
  void finishDoc() override;

  /**
   * Finish writing postings for the current term and populate `state` with
   * the file-pointer metadata needed by the terms dictionary.
   *
   * @param state  a BlockTermState (always IntBlockTermState at runtime)
   *               that has already been filled with docFreq/totalTermFreq
   */
  void finishTerm(lucene::codecs::BlockTermState& state) override;

  /**
   * Encode per-term metadata (file pointers, singleton doc id, skip offset)
   * as a compact delta-coded byte stream.
   *
   * @param out      target data stream
   * @param fieldInfo current field
   * @param state    term state produced by finishTerm()
   * @param absolute true → emit absolute values (not deltas)
   */
  void encodeTerm(lucene::store::DataOutput& out,
                  const lucene::index::FieldInfo& fieldInfo,
                  const lucene::codecs::BlockTermState& state,
                  bool absolute) override;

  /** Returns a freshly allocated IntBlockTermState. */
  std::shared_ptr<lucene::codecs::BlockTermState> newTermState() override;

  /** Write footer checksums and close all open files. */
  void close() override;

 private:
  // -------------------------------------------------------------------------
  // Output streams (nullable)
  // -------------------------------------------------------------------------
  std::shared_ptr<lucene::store::IndexOutput> docOut_;
  std::shared_ptr<lucene::store::IndexOutput> posOut_;  // null if no positions
  std::shared_ptr<lucene::store::IndexOutput> payOut_;  // null if no pay/offsets

  // -------------------------------------------------------------------------
  // Codec helpers
  // -------------------------------------------------------------------------
  ForUtil  forUtil_;   // must outlive pforUtil_
  PForUtil pforUtil_;

  // Skip list writer
  std::unique_ptr<Lucene90SkipWriter> skipWriter_;

  // -------------------------------------------------------------------------
  // Per-term starting file pointers
  // -------------------------------------------------------------------------
  int64_t docStartFP_{0};
  int64_t posStartFP_{0};
  int64_t payStartFP_{0};

  // -------------------------------------------------------------------------
  // Doc-block buffers (length == BLOCK_SIZE)
  // -------------------------------------------------------------------------
  int64_t docDeltaBuffer_[128]{};
  int64_t freqBuffer_[128]{};
  int32_t docBufferUpto_{0};

  // -------------------------------------------------------------------------
  // Pos-block buffers (length == BLOCK_SIZE; null when no positions)
  // -------------------------------------------------------------------------
  int64_t posDeltaBuffer_[128]{};
  int64_t payloadLengthBuffer_[128]{};
  int64_t offsetStartDeltaBuffer_[128]{};
  int64_t offsetLengthBuffer_[128]{};
  int32_t posBufferUpto_{0};

  // -------------------------------------------------------------------------
  // Payload byte pool
  // -------------------------------------------------------------------------
  std::vector<uint8_t> payloadBytes_;
  int32_t payloadByteUpto_{0};

  // -------------------------------------------------------------------------
  // Per-block "last" trackers (for skip data emission)
  // -------------------------------------------------------------------------
  int32_t lastBlockDocID_{-1};
  int64_t lastBlockPosFP_{0};
  int64_t lastBlockPayFP_{0};
  int32_t lastBlockPosBufferUpto_{0};
  int32_t lastBlockPayloadByteUpto_{0};

  // -------------------------------------------------------------------------
  // Per-doc state
  // -------------------------------------------------------------------------
  int32_t lastDocID_{0};
  int32_t lastPosition_{0};
  int32_t lastStartOffset_{0};
  int32_t docCount_{0};

  // -------------------------------------------------------------------------
  // Field flags
  // -------------------------------------------------------------------------
  bool fieldHasNorms_{false};
  lucene::index::NumericDocValues* norms_{nullptr};

  // -------------------------------------------------------------------------
  // Delta-coding state for encodeTerm()
  // -------------------------------------------------------------------------
  // Sentinel "empty" state (all zeros / -1) so the first term can always
  // be delta-coded relative to it.
  struct EmptyState {
    int64_t docStartFP{0};
    int64_t posStartFP{0};
    int64_t payStartFP{0};
    int32_t singletonDocID{-1};
  };

  // Last IntBlockTermState that was successfully encoded; used for deltas.
  // We store a copy of the relevant fields inline to avoid a heap allocation.
  int64_t lastDocStartFP_{0};
  int64_t lastPosStartFP_{0};
  int64_t lastPayStartFP_{0};
  int32_t lastSingletonDocID_{-1};
};

}  // namespace lucene::codecs::lucene90
