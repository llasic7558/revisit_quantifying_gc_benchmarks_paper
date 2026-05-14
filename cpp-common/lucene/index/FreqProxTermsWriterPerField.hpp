#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "FieldInfo.hpp"
#include "FieldInvertState.hpp"
#include "FreqProxPostingsArray.hpp"
#include "IndexOptions.hpp"
#include "ParallelPostingsArray.hpp"
#include "TermsHash.hpp"
#include "TermsHashPerField.hpp"

namespace lucene::index {

/**
 * Concrete TermsHashPerField that records per-term (docID, freq, position,
 * offset) data into a FreqProxPostingsArray and writes the posting byte
 * streams used by Lucene90BlockTreeTermsWriter.
 *
 * Stream layout (matches Java):
 *   stream 0 — doc-delta / freq interleaved (doc stream)
 *   stream 1 — prox / offset stream  (only present when hasProx==true)
 *
 * Encoding (Java-identical, required for correct read-back):
 *
 * Doc stream (stream 0), written when a term transitions to a NEW document:
 *   if freq == 1:
 *     writeVInt(0, lastDocCodes[termID] | 1)   // delta<<1 | 1
 *   else:
 *     writeVInt(0, lastDocCodes[termID])        // delta<<1
 *     writeVInt(0, termFreqs[termID])           // freq
 *   Then lastDocCodes[termID] = (newDocID - lastDocIDs[termID]) << 1
 *        lastDocIDs[termID]   = newDocID
 *
 * On newTerm (first time this term appears in the segment):
 *   lastDocIDs[termID]   = docID
 *   lastDocCodes[termID] = docID << 1   (docID treated as delta from 0)
 *   termFreqs[termID]    = 1
 *
 * Prox stream (stream 1), written per position:
 *   if no payload: writeVInt(1, proxCode << 1)
 *   if payload:    writeVInt(1, (proxCode << 1) | 1) + length + bytes
 *
 *   On newTerm: proxCode = fieldState.position  (position 0-delta)
 *   On addTerm (same doc): proxCode = position - lastPositions[termID]
 *
 * Offset stream (within stream 1, after prox):
 *   writeVInt(1, startOffset - lastOffsets[termID])
 *   writeVInt(1, endOffset - startOffset)
 *   lastOffsets[termID] = startOffset
 *
 * Mirrors org.apache.lucene.index.FreqProxTermsWriterPerField (Lucene 9.7.0).
 * Phase 5 simplification: no payload support (payloadAttribute always null),
 * no custom TermFrequencyAttribute (freq always 1 per position call).
 */
class FreqProxTermsWriterPerField : public TermsHashPerField {
 public:
  /// True when IndexOptions >= DOCS_AND_FREQS.
  bool hasFreq;
  /// True when IndexOptions >= DOCS_AND_FREQS_AND_POSITIONS.
  bool hasProx;
  /// True when IndexOptions >= DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS.
  bool hasOffsets;

  /// Typed alias of postingsArray_ (set in newPostingsArray()).
  std::shared_ptr<FreqProxPostingsArray> freqProxPostingsArray_;

  FreqProxTermsWriterPerField(
      std::shared_ptr<FieldInvertState> invertState,
      std::shared_ptr<TermsHash> termsHash,
      FieldInfo& fieldInfo,
      std::shared_ptr<TermsHashPerField> nextPerField);

  // -----------------------------------------------------------------------
  // Public accessors used by the test
  // -----------------------------------------------------------------------
  const FieldInvertState& fieldState() const { return *fieldState_; }

 protected:
  // -----------------------------------------------------------------------
  // TermsHashPerField hooks
  // -----------------------------------------------------------------------
  void newTerm(int32_t termID, int32_t docID) override;
  void addTerm(int32_t termID, int32_t docID) override;
  void newPostingsArray() override;
  std::shared_ptr<ParallelPostingsArray> createPostingsArray(int32_t size) override;

 private:
  // -----------------------------------------------------------------------
  // Helpers
  // -----------------------------------------------------------------------

  /**
   * Write a prox entry for termID.
   * proxCode is the raw delta: position (newTerm) or position-lastPosition (addTerm).
   * Payload is not supported in Phase 5; always writes proxCode<<1.
   * After writing, updates lastPositions[termID] = fieldState_.position.
   */
  void writeProx(int32_t termID, int32_t proxCode);

  /**
   * Write offset deltas for termID into stream 1.
   * offsetAccum is the fieldState_.offset accumulated value.
   * startOffset = offsetAccum + offsetAttribute.startOffset()  — but since
   * Phase 5 has no offset attribute, we use fieldState_.offset directly as
   * both start and end (zero-length token offsets, consistent with Java when
   * offsetAttribute is null — but in practice Phase 5 tests don't exercise
   * this path).  If hasOffsets is true, the test must set fieldState_.offset
   * manually and this method writes the delta from lastOffsets.
   *
   * In Phase 5 the FieldInvertState has no offsetAttribute so we skip
   * offset writing here.  hasOffsets is always false in the current test.
   */
  void writeOffsets(int32_t termID, int32_t startOffset, int32_t endOffset);

  /// Returns the term frequency to use for the current token (always 1 in Phase 5).
  static int32_t getTermFreq() { return 1; }

  std::shared_ptr<FieldInvertState> fieldState_;
  FieldInfo& fieldInfo_;
};

}  // namespace lucene::index
