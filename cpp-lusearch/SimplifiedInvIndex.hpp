#ifndef CPP_LUSEARCH_SIMPLIFIED_INVINDEX_HPP
#define CPP_LUSEARCH_SIMPLIFIED_INVINDEX_HPP

// L3 below-codec boundary: reads c-luindex's binary format per
// cpp-lusearch/INDEX_FORMAT.md. Algorithm transliterated from
// benchmarks/c-lusearch/index_reader.c.
//
// Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
// Phase 9 will delete this file entirely per the design spec.

#ifdef CPP_LUSEARCH_LEGACY_FORMAT

#include "BytesRef.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cpplusearch {

struct Posting {
    uint32_t docId;
    uint32_t termFreq;
};

struct TermEntry {
    std::shared_ptr<lucene::BytesRef> term;
    std::vector<Posting> postings;
};

class SimplifiedInvIndex {
public:
    static std::shared_ptr<SimplifiedInvIndex> load(const std::string& dir);

    int numTerms() const;
    int numDocs() const;
    int64_t sumTotalTermFreq() const;
    float avgDocLength() const;

    const TermEntry* lookup(const lucene::BytesRef& term) const;
    const std::vector<uint8_t>* norms() const;
    const std::vector<TermEntry>& allTerms() const;

private:
    SimplifiedInvIndex() = default;
    std::vector<TermEntry> terms_;
    int numDocs_ = 0;
    int64_t sumTotalTermFreq_ = 0;
    float avgDocLength_ = 0.0f;
    std::shared_ptr<std::vector<uint8_t>> norms_;
};

}  // namespace cpplusearch

#endif  // CPP_LUSEARCH_LEGACY_FORMAT
#endif  // CPP_LUSEARCH_SIMPLIFIED_INVINDEX_HPP
