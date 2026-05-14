#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.PushPostingsWriterBase.
// Extension of PostingsWriterBase that adds a push (SAX-style) API for writing
// each element of the postings one at a time.
//
// Phase 4 Task 4.

#include <memory>

#include "PostingsWriterBase.hpp"
#include "../index/IndexOptions.hpp"

namespace lucene::index {
class NumericDocValues;
class PostingsEnum;
}  // namespace lucene::index

namespace lucene::util {
class FixedBitSet;
}  // namespace lucene::util

namespace lucene::codecs {

class BlockTermState;

/**
 * Extension of PostingsWriterBase that adds a push (SAX-style) API for writing
 * postings element by element: startDoc → addPosition* → finishDoc per document.
 *
 * writeTerm() is a non-virtual final template method that orchestrates the loop
 * over a TermsEnum's postings, calling the pure-virtual push methods in order.
 *
 * Mirrors org.apache.lucene.codecs.PushPostingsWriterBase.
 *
 * @lucene.experimental
 */
class PushPostingsWriterBase : public PostingsWriterBase {
 public:
  PushPostingsWriterBase();
  ~PushPostingsWriterBase() override;

  // -------------------------------------------------------------------------
  // Pure-virtual push interface (subclasses must implement)
  // -------------------------------------------------------------------------

  /** Return a newly created empty TermState. */
  virtual std::shared_ptr<BlockTermState> newTermState() = 0;

  /**
   * Start a new term. A matching finishTerm() is called only if the term has
   * at least one document.
   */
  virtual void startTerm(lucene::index::NumericDocValues* norms) = 0;

  /**
   * Finish the current term. The provided BlockTermState contains the term's
   * summary statistics and will hold metadata from PBF when returned.
   */
  virtual void finishTerm(BlockTermState& state) = 0;

  /**
   * Add a new document for this term. freq will be -1 when term frequencies
   * are omitted for the field.
   */
  virtual void startDoc(int docID, int freq) = 0;

  /**
   * Add a new position and optional payload and start/end offsets.
   * A null payload means no payload; a non-null payload with zero length also
   * means no payload. Caller may reuse the BytesRef for the payload between
   * calls (method must fully consume the payload). startOffset and endOffset
   * will be -1 when offsets are not indexed.
   */
  virtual void addPosition(int position,
                           const lucene::BytesRef* payload,
                           int startOffset,
                           int endOffset) = 0;

  /** Called when all positions and payloads for the current doc are done. */
  virtual void finishDoc() = 0;

  // -------------------------------------------------------------------------
  // setField — non-pure override (computes enumFlags and boolean helpers)
  // -------------------------------------------------------------------------

  /**
   * Sets the current field for writing; computes writeFreqs, writePositions,
   * writeOffsets, writePayloads, and enumFlags from FieldInfo.
   */
  void setField(const lucene::index::FieldInfo& fieldInfo) override;

  // -------------------------------------------------------------------------
  // writeTerm — final template method (not overridable by subclasses)
  // -------------------------------------------------------------------------

  /**
   * Orchestrates the push loop: startTerm → (startDoc / addPosition* /
   * finishDoc)* → finishTerm. Returns null if no documents were found.
   */
  std::shared_ptr<BlockTermState> writeTerm(
      const lucene::BytesRef& term,
      lucene::index::TermsEnum& termsEnum,
      lucene::util::FixedBitSet& docsSeen,
      NormsProducer* norms) final;

 protected:
  /** FieldInfo of the current field being written. */
  const lucene::index::FieldInfo* fieldInfo_{nullptr};

  /** IndexOptions of the current field being written. */
  lucene::index::IndexOptions indexOptions_{lucene::index::IndexOptions::NONE};

  /** True if the current field writes freqs. */
  bool writeFreqs_{false};

  /** True if the current field writes positions. */
  bool writePositions_{false};

  /** True if the current field writes payloads. */
  bool writePayloads_{false};

  /** True if the current field writes offsets. */
  bool writeOffsets_{false};

 private:
  // Reused across writeTerm calls to avoid re-allocating the PostingsEnum.
  lucene::index::PostingsEnum* postingsEnum_{nullptr};
  int enumFlags_{0};
};

}  // namespace lucene::codecs
