#ifndef CPP_COMMON_LUCENE_TOP_DOCS_COLLECTOR_HPP
#define CPP_COMMON_LUCENE_TOP_DOCS_COLLECTOR_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TopDocsCollector.
// Abstract base for collectors that return TopDocs. Holds a PriorityQueue
// of shared_ptr<ScoreDoc> (matches HitQueue's element type) and a
// totalHits counter. Concrete subclasses (TopScoreDocCollector) override
// getLeafCollector to produce the per-leaf collection loop.
//
// HOT: TopDocsCollector.topDocs has 10 samples in the JFR profile.

#include "Collector.hpp"
#include "PriorityQueue.hpp"
#include "ScoreDoc.hpp"
#include "TopDocs.hpp"
#include "TotalHits.hpp"
#include <memory>

namespace lucene {

class TopDocsCollector : public Collector {
public:
    explicit TopDocsCollector(std::shared_ptr<PriorityQueue<std::shared_ptr<ScoreDoc>>> pq);
    ~TopDocsCollector() override = default;

    // Total matched doc count. Incremented by the per-leaf collect() method
    // in concrete subclasses.
    int32_t getTotalHits() const { return totalHits_; }

    // HOT (10 samples). Build a TopDocs from the accumulated hits.
    TopDocs topDocs();

protected:
    // Populate `results` with the top `howMany` ScoreDocs in descending
    // score order (pq is a min-heap, so pop() returns the smallest; we
    // fill results from the end).
    virtual void populateResults(std::vector<ScoreDoc>& results, int howMany);

    // Override point for subclasses that collect fewer hits than pq.size
    // (e.g., because the threshold wasn't reached). Default: min(totalHits, pq.size).
    virtual int topDocsSize() const;

    // Factory for the final TopDocs. Default wraps results + totalHits.
    virtual TopDocs newTopDocs(std::vector<ScoreDoc> results);

    std::shared_ptr<PriorityQueue<std::shared_ptr<ScoreDoc>>> pq_;
    int32_t                                                   totalHits_;
    TotalHits::Relation                                       totalHitsRelation_;
};

}  // namespace lucene

#endif
