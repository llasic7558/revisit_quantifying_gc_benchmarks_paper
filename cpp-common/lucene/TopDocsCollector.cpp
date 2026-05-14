#include "TopDocsCollector.hpp"
#include <utility>
#include <memory>

namespace lucene {

TopDocsCollector::TopDocsCollector(
        std::shared_ptr<PriorityQueue<std::shared_ptr<ScoreDoc>>> pq)
    : pq_(std::move(pq)),
      totalHits_(0),
      totalHitsRelation_(TotalHits::Relation::EQUAL_TO) {}

int TopDocsCollector::topDocsSize() const {
    // Number of valid PQ entries. When the pq is pre-populated with
    // sentinels (HitQueue with prePopulate=true), pq.size() is maxSize but
    // only totalHits of those were actually added. Use the smaller of the
    // two as Java does.
    int pqSize = pq_ ? pq_->size() : 0;
    return (totalHits_ < pqSize) ? totalHits_ : pqSize;
}

// Transliterated from Java's TopDocsCollector.populateResults(results, howMany):
//   for (int i = howMany - 1; i >= 0; i--) { results[i] = pq.pop(); }
// pq.pop() returns the least-scoring entry (min-heap), so filling from the
// end yields descending-score order at positions [0..howMany).
void TopDocsCollector::populateResults(std::vector<ScoreDoc>& results, int howMany) {
    results.resize(static_cast<size_t>(howMany));
    for (int i = howMany - 1; i >= 0; i--) {
        auto sd = pq_->pop();
        if (sd) {
            results[static_cast<size_t>(i)] = *sd;
        }
    }
}

TopDocs TopDocsCollector::newTopDocs(std::vector<ScoreDoc> results) {
    return TopDocs(TotalHits(totalHits_, totalHitsRelation_),
                   std::move(results));
}

// Transliterated from Java TopDocsCollector.topDocs(). The paginating
// topDocs(start, howMany) overload is Rule 4 (not ported).
TopDocs TopDocsCollector::topDocs() {
    int size = topDocsSize();
    std::vector<ScoreDoc> results;
    if (size > 0) {
        // Lucene's pattern: pop (pq.size() - size) "extra" sentinels first,
        // then populate results from the remaining valid entries.
        for (int i = pq_->size() - size; i > 0; i--) {
            pq_->pop();
        }
        populateResults(results, size);
    }
    return newTopDocs(std::move(results));
}

}  // namespace lucene
