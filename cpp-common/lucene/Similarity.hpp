#ifndef CPP_COMMON_LUCENE_SIMILARITY_HPP
#define CPP_COMMON_LUCENE_SIMILARITY_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.similarities.Similarity.
// Abstract scoring strategy; BM25Similarity is the concrete we port.

#include "CollectionStatistics.hpp"
#include "SimScorer.hpp"
#include "TermStatistics.hpp"
#include <memory>
#include <vector>

namespace lucene {

class Similarity {
public:
    virtual ~Similarity() = default;

    // Build a scorer for the given (collection, term-set) stats.
    // Lucene's signature allows multi-term scorers (phrase queries etc.);
    // for Phase β we only need single-term. The vector makes future phrase
    // support straightforward without breaking the interface.
    virtual std::shared_ptr<SimScorer> scorer(
        float boost,
        const CollectionStatistics& collectionStats,
        const std::vector<TermStatistics>& termStats) = 0;
};

}  // namespace lucene

#endif
