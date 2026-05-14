#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.TermsEnum
// (and org.apache.lucene.index.BaseTermsEnum for the seek-by-term-state variant).
//
// TermsEnum is the primary API for iterating / seeking over the terms
// within a single field.  Concrete implementation: SegmentTermsEnum (Task 18).
//
// Phase 2 Task 18.

#include <cstdint>
#include <memory>
#include <stdexcept>

#include "../BytesRef.hpp"
#include "../codecs/BlockTermState.hpp"
#include "PostingsEnum.hpp"

namespace lucene::index {

/**
 * Seek return value for seekCeil().
 */
enum class SeekStatus {
  /** The target term was found exactly. */
  FOUND,
  /** The target was not found; the enum is positioned to the first term > target. */
  NOT_FOUND,
  /** No more terms exist that are >= target. */
  END
};

/**
 * Abstract iteration over terms within a single field.
 * Mirrors org.apache.lucene.index.TermsEnum.
 *
 * This is a minimal port containing the methods actually called by
 * TermQuery / IndexSearcher in Phase 2/3.  Unneeded methods throw by default.
 */
class TermsEnum {
 public:
  virtual ~TermsEnum() = default;

  // -------------------------------------------------------------------------
  // Seek methods
  // -------------------------------------------------------------------------

  /**
   * Seek to the exact target term.
   * @return true if the term was found, false otherwise.
   */
  virtual bool seekExact(const lucene::BytesRef& target) {
    throw std::logic_error("TermsEnum::seekExact(BytesRef) not implemented");
  }

  /**
   * Seek to the first term >= target.
   * @return SeekStatus indicating whether target was found exactly,
   *         found in range, or exhausted.
   */
  virtual SeekStatus seekCeil(const lucene::BytesRef& target) {
    throw std::logic_error("TermsEnum::seekCeil not implemented");
  }

  /**
   * Expert: seek to the provided term state (no I/O, just restores saved state).
   */
  virtual void seekExact(const lucene::BytesRef& target,
                         const lucene::codecs::BlockTermState& state) {
    throw std::logic_error("TermsEnum::seekExact(BytesRef, TermState) not implemented");
  }

  /**
   * Seek by ordinal.  Usually UnsupportedOperationException.
   */
  virtual void seekExact(int64_t ord) {
    throw std::logic_error("TermsEnum::seekExact(long) not supported");
  }

  // -------------------------------------------------------------------------
  // Iteration
  // -------------------------------------------------------------------------

  /**
   * Advance to the next term, returning it as a BytesRef (valid until the
   * next call), or nullptr if exhausted.
   */
  virtual const lucene::BytesRef* next() {
    throw std::logic_error("TermsEnum::next() not implemented");
  }

  // -------------------------------------------------------------------------
  // Current-term accessors
  // -------------------------------------------------------------------------

  /** Returns the current term, or nullptr if none. */
  virtual const lucene::BytesRef* term() const {
    throw std::logic_error("TermsEnum::term() not implemented");
  }

  /** Ordinal of the current term.  Usually UnsupportedOperationException. */
  virtual int64_t ord() const {
    throw std::logic_error("TermsEnum::ord() not supported");
  }

  /** Number of documents that contain the current term. */
  virtual int32_t docFreq() {
    throw std::logic_error("TermsEnum::docFreq() not implemented");
  }

  /** Sum of the frequencies of the current term across all documents. */
  virtual int64_t totalTermFreq() {
    throw std::logic_error("TermsEnum::totalTermFreq() not implemented");
  }

  // -------------------------------------------------------------------------
  // Postings access
  // -------------------------------------------------------------------------

  /**
   * Return postings for the current term.
   * @param reuse  optional existing PostingsEnum to reuse (may be nullptr).
   * @param flags  PostingsEnum flags (NONE, FREQS, POSITIONS …).
   */
  virtual std::unique_ptr<PostingsEnum> postings(PostingsEnum* reuse, int flags) {
    throw std::logic_error("TermsEnum::postings() not implemented");
  }

  /**
   * Return an ImpactsEnum for WAND / block-max scoring.
   * Falls back to postings() for the basic DaCapo port.
   */
  virtual std::unique_ptr<PostingsEnum> impacts(int flags) {
    // Default: fall back to postings with no reuse.
    return postings(nullptr, flags);
  }

  // -------------------------------------------------------------------------
  // Term-state snapshot
  // -------------------------------------------------------------------------

  /**
   * Capture the current term state for later seek-by-state.
   * Returns a heap-allocated clone.
   */
  virtual std::unique_ptr<lucene::codecs::BlockTermState> termState() {
    throw std::logic_error("TermsEnum::termState() not implemented");
  }
};

}  // namespace lucene::index
