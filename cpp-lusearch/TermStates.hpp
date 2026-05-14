#ifndef CPP_LUSEARCH_TERM_STATES_HPP
#define CPP_LUSEARCH_TERM_STATES_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.TermStates.
// Simplified for the single-segment cpp-lusearch reader: a TermStates holds
// the aggregate docFreq + totalTermFreq for a term across all segments
// (which in our case is one segment). The Java class additionally caches
// per-segment TermState for seekExact; we don't need that because
// SimplifiedInvIndex lookups are hash-table O(1) with no per-call state.

#include "Term.hpp"
#include <cstdint>
#include <memory>

namespace cpplusearch {

class IndexReader;   // forward — Phase β

class TermStates {
public:
    TermStates(int64_t docFreq, int64_t totalTermFreq);

    int64_t docFreq()        const { return docFreq_; }
    int64_t totalTermFreq()  const { return totalTermFreq_; }

    // HOT per REACHABLE_SET §5 (4 samples at .build). Aggregates per-leaf
    // stats; cpp-lusearch has one leaf so we simply read docFreq /
    // totalTermFreq from `reader` and construct a TermStates. needsScores
    // matches Java — if false, the stats aren't consulted at score time;
    // we still collect them for simplicity.
    static std::shared_ptr<TermStates> build(
        IndexReader& topReader,
        const lucene::Term& term,
        bool needsScores);

private:
    int64_t docFreq_;
    int64_t totalTermFreq_;
};

}  // namespace cpplusearch

#endif
