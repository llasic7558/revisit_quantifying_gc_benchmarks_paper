#ifndef CPP_COMMON_LUCENE_BULK_SCORER_HPP
#define CPP_COMMON_LUCENE_BULK_SCORER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.BulkScorer.
// Abstract — drives a scorer through a doc-id range into a LeafCollector.

#include "DocIdSetIterator.hpp"
#include <cstdint>

namespace lucene {

class LeafCollector;

class BulkScorer {
public:
    virtual ~BulkScorer();

    // Score all docs in [min, max). Returns the next-to-score doc, or
    // DocIdSetIterator::NO_MORE_DOCS when done. Default impl is a loop.
    virtual int score(LeafCollector& collector, int min, int max) = 0;

    // Convenience: score everything. Calls score(collector, 0, NO_MORE_DOCS)
    // until exhausted.
    void scoreAll(LeafCollector& collector) {
        int next = 0;
        while (next != DocIdSetIterator::NO_MORE_DOCS) {
            next = score(collector, next, DocIdSetIterator::NO_MORE_DOCS);
        }
    }

    // Upper bound on doc count that will be scored.
    virtual int64_t cost() const = 0;
};

}  // namespace lucene

#endif
