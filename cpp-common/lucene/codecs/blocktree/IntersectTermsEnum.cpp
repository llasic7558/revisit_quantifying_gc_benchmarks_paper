// Stub transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.IntersectTermsEnum
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Phase 2 Task 19.

#include "IntersectTermsEnum.hpp"

#include <stdexcept>
#include <memory>

namespace lucene::codecs::blocktree {

// ---------------------------------------------------------------------------
// Helper macro — all methods share the same message
// ---------------------------------------------------------------------------

#define UNIMPLEMENTED() \
  throw std::logic_error("IntersectTermsEnum not implemented in Phase 2")

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

IntersectTermsEnum::IntersectTermsEnum(FieldReader* /*fr*/) {
  // Stub — nothing to initialise.
}

// ---------------------------------------------------------------------------
// TermsEnum overrides
// ---------------------------------------------------------------------------

const lucene::BytesRef* IntersectTermsEnum::next() { UNIMPLEMENTED(); }

lucene::index::SeekStatus IntersectTermsEnum::seekCeil(
    const lucene::BytesRef& /*target*/) {
  UNIMPLEMENTED();
}

bool IntersectTermsEnum::seekExact(const lucene::BytesRef& /*target*/) {
  UNIMPLEMENTED();
}

void IntersectTermsEnum::seekExact(int64_t /*ord*/) { UNIMPLEMENTED(); }

void IntersectTermsEnum::seekExact(
    const lucene::BytesRef& /*target*/,
    const lucene::codecs::BlockTermState& /*state*/) {
  UNIMPLEMENTED();
}

const lucene::BytesRef* IntersectTermsEnum::term() const { UNIMPLEMENTED(); }

int64_t IntersectTermsEnum::ord() const { UNIMPLEMENTED(); }

int32_t IntersectTermsEnum::docFreq() { UNIMPLEMENTED(); }

int64_t IntersectTermsEnum::totalTermFreq() { UNIMPLEMENTED(); }

std::unique_ptr<lucene::index::PostingsEnum> IntersectTermsEnum::postings(
    lucene::index::PostingsEnum* /*reuse*/, int /*flags*/) {
  UNIMPLEMENTED();
}

std::unique_ptr<lucene::index::PostingsEnum> IntersectTermsEnum::impacts(
    int /*flags*/) {
  UNIMPLEMENTED();
}

std::unique_ptr<lucene::codecs::BlockTermState>
IntersectTermsEnum::termState() {
  UNIMPLEMENTED();
}

#undef UNIMPLEMENTED

}  // namespace lucene::codecs::blocktree
