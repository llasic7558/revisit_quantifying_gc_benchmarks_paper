#ifndef CPP_COMMON_LUCENE_TERM_STATISTICS_HPP
#define CPP_COMMON_LUCENE_TERM_STATISTICS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TermStatistics.
// Plain data class — per-term stats used by Similarity scoring.

#include "BytesRef.hpp"
#include <cstdint>
#include <memory>
#include <utility>

namespace lucene {

class TermStatistics {
public:
    std::shared_ptr<BytesRef> term;
    int64_t docFreq;
    int64_t totalTermFreq;

    TermStatistics(std::shared_ptr<BytesRef> t, int64_t df, int64_t ttf)
        : term(std::move(t)), docFreq(df), totalTermFreq(ttf) {}
};

}  // namespace lucene

#endif
