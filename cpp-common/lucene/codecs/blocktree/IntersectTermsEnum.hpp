#pragma once

// Stub transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.IntersectTermsEnum
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// DaCapo lusearch does not exercise automaton-prefix (intersect) queries, so
// this is a pure stub.  Every method throws UnsupportedOperationException.
// Full port deferred to a future phase.
//
// Phase 2 Task 19.

#include <cstdint>
#include <memory>
#include <stdexcept>

#include "../../BytesRef.hpp"
#include "../../index/TermsEnum.hpp"
#include "../BlockTermState.hpp"

namespace lucene::codecs::blocktree {

// Forward declarations
class FieldReader;

/**
 * Stub implementation of the automaton-intersection terms enum.
 *
 * Java equivalent: IntersectTermsEnum (package-private, extends BaseTermsEnum)
 * in org.apache.lucene.codecs.lucene90.blocktree.
 *
 * Every method throws std::logic_error("IntersectTermsEnum not implemented in Phase 2").
 */
class IntersectTermsEnum : public lucene::index::TermsEnum {
 public:
  /**
   * Stub constructor — mirrors the Java signature but stores nothing.
   *
   * Java: IntersectTermsEnum(FieldReader fr, Automaton automaton,
   *                          RunAutomaton runAutomaton, BytesRef commonSuffix,
   *                          BytesRef startTerm)
   *
   * We accept a FieldReader pointer (same first arg) and swallow the rest as
   * opaque void* to keep the stub self-contained without pulling in automaton
   * headers.
   */
  explicit IntersectTermsEnum(FieldReader* fr);
  ~IntersectTermsEnum() override = default;

  // -------------------------------------------------------------------------
  // TermsEnum overrides — all throw
  // -------------------------------------------------------------------------

  const lucene::BytesRef* next() override;

  lucene::index::SeekStatus seekCeil(const lucene::BytesRef& target) override;

  bool seekExact(const lucene::BytesRef& target) override;

  void seekExact(int64_t ord) override;

  void seekExact(const lucene::BytesRef& target,
                 const lucene::codecs::BlockTermState& state) override;

  const lucene::BytesRef* term() const override;

  int64_t ord() const override;

  int32_t docFreq() override;

  int64_t totalTermFreq() override;

  std::unique_ptr<lucene::index::PostingsEnum> postings(
      lucene::index::PostingsEnum* reuse, int flags) override;

  std::unique_ptr<lucene::index::PostingsEnum> impacts(int flags) override;

  std::unique_ptr<lucene::codecs::BlockTermState> termState() override;
};

}  // namespace lucene::codecs::blocktree
