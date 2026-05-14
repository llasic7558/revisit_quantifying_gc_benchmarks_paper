#pragma once

// Mirrors the inner class Lucene90PostingsFormat.IntBlockTermState from
// Apache Lucene 9.7.0.  This is the per-term state subtype used by
// Lucene90PostingsReader to remember file-pointer offsets for the
// .doc / .pos / .pay files.
//
// The class is declared as a header-only POD struct — no .cpp needed.
// Phase 2 Task 14.

#include <cstdint>
#include <string>

#include "../BlockTermState.hpp"

namespace lucene::codecs::lucene90 {

/**
 * Holds all state required for Lucene90PostingsReader to produce a
 * PostingsEnum without re-seeking the terms dict.
 *
 * @lucene.internal
 */
struct IntBlockTermState : public lucene::codecs::BlockTermState {
  /** File pointer to the start of the doc ids enumeration (.doc file). */
  int64_t docStartFP{0};

  /** File pointer to the start of the positions enumeration (.pos file). */
  int64_t posStartFP{0};

  /** File pointer to the start of the payloads enumeration (.pay file). */
  int64_t payStartFP{0};

  /**
   * File offset for the start of the skip list, relative to docStartFP.
   * -1 if there is no skip data (docFreq <= BLOCK_SIZE).
   */
  int64_t skipOffset{-1};

  /**
   * File offset for the last position in the last block (.pos file).
   * -1 if totalTermFreq <= BLOCK_SIZE.
   */
  int64_t lastPosBlockOffset{-1};

  /**
   * The singleton docid when the term appears in exactly one document,
   * otherwise -1.  When set, freq is always implicitly totalTermFreq.
   */
  int32_t singletonDocID{-1};

  IntBlockTermState() = default;

  /** Deep-copy from another IntBlockTermState. */
  void copyFrom(const BlockTermState& _other) override {
    BlockTermState::copyFrom(_other);
    const auto& other = static_cast<const IntBlockTermState&>(_other);
    docStartFP        = other.docStartFP;
    posStartFP        = other.posStartFP;
    payStartFP        = other.payStartFP;
    skipOffset        = other.skipOffset;
    lastPosBlockOffset = other.lastPosBlockOffset;
    singletonDocID    = other.singletonDocID;
  }

  std::string toString() const override {
    return BlockTermState::toString() +
           " docStartFP="        + std::to_string(docStartFP) +
           " posStartFP="        + std::to_string(posStartFP) +
           " payStartFP="        + std::to_string(payStartFP) +
           " lastPosBlockOffset=" + std::to_string(lastPosBlockOffset) +
           " singletonDocID="    + std::to_string(singletonDocID);
  }
};

}  // namespace lucene::codecs::lucene90
