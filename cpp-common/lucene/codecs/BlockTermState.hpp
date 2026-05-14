#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.BlockTermState.
// Holds all state required for PostingsReaderBase to produce a PostingsEnum
// without re-seeking the terms dict.
//
// Java hierarchy: TermState → OrdTermState → BlockTermState.
// We flatten OrdTermState into BlockTermState (no need for the intermediate
// class in C++ since OrdTermState adds only `ord`).
//
// Phase 2 Task 14.

#include <cstdint>
#include <string>

namespace lucene::codecs {

/**
 * Holds per-term state used to produce a postings iterator without
 * re-seeking the term dictionary.
 *
 * @lucene.internal
 */
class BlockTermState {
 public:
  // -------------------------------------------------------------------------
  // OrdTermState fields
  // -------------------------------------------------------------------------

  /** Term ordinal, i.e. its position in the full list of sorted terms. */
  int64_t ord{0};

  // -------------------------------------------------------------------------
  // BlockTermState fields
  // -------------------------------------------------------------------------

  /** How many docs have this term. */
  int32_t docFreq{0};

  /** Total number of occurrences of this term across all documents. */
  int64_t totalTermFreq{0};

  /** The term's ord in the current block. */
  int32_t termBlockOrd{0};

  /** File pointer into the primary terms-dict file (_X.tim) for this term. */
  int64_t blockFilePointer{0};

  // -------------------------------------------------------------------------
  // Construction / copy
  // -------------------------------------------------------------------------

  BlockTermState() = default;
  virtual ~BlockTermState() = default;

  /** Copy all fields from another BlockTermState. */
  virtual void copyFrom(const BlockTermState& other) {
    ord              = other.ord;
    docFreq          = other.docFreq;
    totalTermFreq    = other.totalTermFreq;
    termBlockOrd     = other.termBlockOrd;
    blockFilePointer = other.blockFilePointer;
  }

  virtual std::string toString() const {
    return "docFreq=" + std::to_string(docFreq) +
           " totalTermFreq=" + std::to_string(totalTermFreq) +
           " termBlockOrd=" + std::to_string(termBlockOrd) +
           " blockFP=" + std::to_string(blockFilePointer);
  }
};

}  // namespace lucene::codecs
