#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.PostingsEnum.
// Abstract extension of DocIdSetIterator that adds freq(), position, offsets,
// payloads.  Concrete implementations live in lucene::codecs::lucene90.
//
// Phase 2 Task 15.

#include <cstdint>
#include <memory>

#include "../BytesRef.hpp"
#include "../DocIdSetIterator.hpp"

namespace lucene::index {

/**
 * Abstract iteration over postings (docids, freqs, positions, offsets, payloads).
 *
 * Flags control which data is materialised; unsupported features return -1 / null.
 */
class PostingsEnum : public ::lucene::DocIdSetIterator {
 public:
  // -------------------------------------------------------------------------
  // Flags (mirrors Java short constants — stored as int for C++ convenience)
  // -------------------------------------------------------------------------

  /** No optional data requested. */
  static constexpr int NONE = 0;

  /** Request per-document term frequencies. */
  static constexpr int FREQS = 1 << 3;

  /** Request term positions (implies FREQS). */
  static constexpr int POSITIONS = FREQS | (1 << 4);

  /** Request term offsets (implies POSITIONS). */
  static constexpr int OFFSETS = POSITIONS | (1 << 5);

  /** Request payloads (implies POSITIONS). */
  static constexpr int PAYLOADS = POSITIONS | (1 << 6);

  /** Request everything: positions, offsets and payloads. */
  static constexpr int ALL = OFFSETS | PAYLOADS;

  // -------------------------------------------------------------------------
  // Utility
  // -------------------------------------------------------------------------

  /** Returns true if the given feature bits are all set in flags. */
  static bool featureRequested(int flags, int feature) {
    return (flags & feature) == feature;
  }

  // -------------------------------------------------------------------------
  // Abstract interface (added on top of DocIdSetIterator)
  // -------------------------------------------------------------------------

  /**
   * Returns the frequency of the current term in the current document.
   * Returns 1 if the field was indexed as DOCS only.
   */
  virtual int freq() const = 0;

  /**
   * Advances to the next position.
   * Only valid after a successful nextDoc() / advance() when POSITIONS was requested.
   * Returns -1 for BlockDocsEnum (no positions).
   */
  virtual int nextPosition() = 0;

  /**
   * Start offset of the current position, or -1 if offsets were not indexed / not requested.
   */
  virtual int startOffset() const = 0;

  /**
   * End offset of the current position, or -1 if offsets were not indexed / not requested.
   */
  virtual int endOffset() const = 0;

  /**
   * Returns the payload for the current position, or nullptr if none.
   * The returned pointer is valid until the next call to nextPosition().
   */
  virtual const ::lucene::BytesRef* getPayload() const = 0;

 protected:
  PostingsEnum() = default;
};

}  // namespace lucene::index
