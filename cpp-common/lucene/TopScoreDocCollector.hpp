#ifndef CPP_COMMON_LUCENE_TOP_SCORE_DOC_COLLECTOR_HPP
#define CPP_COMMON_LUCENE_TOP_SCORE_DOC_COLLECTOR_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TopScoreDocCollector
// (SimpleTopScoreDocCollector only). HOT — 41 samples at
// updateMinCompetitiveScore (no-op in Phase δ; see .cpp for rationale) + 4
// samples at the inner SLC.collect.
//
// Rule-4-skipped components:
//   - PagingTopScoreDocCollector (after-doc pagination)
//   - HitsThresholdChecker (block-max threshold short-circuit)
//   - MaxScoreAccumulator (shared min-score across threads)

#include "ScoreMode.hpp"
#include "TopDocsCollector.hpp"
#include <memory>

namespace lucene {

class TopScoreDocCollector : public TopDocsCollector {
public:
    // Factory — returns a TopScoreDocCollector configured for `numHits`.
    // Java also takes a totalHitsThreshold for block-max skipping; Phase δ
    // ignores it and always collects every hit.
    static std::shared_ptr<TopScoreDocCollector> create(int numHits);

    // Collector interface.
    std::shared_ptr<LeafCollector> getLeafCollector(
        cpplusearch::LeafReader& leaf, int docBase = 0) override;

    // Phase δ collectors always want scores (COMPLETE). TOP_SCORES would
    // require implementing updateMinCompetitiveScore + block-max skipping
    // in TermScorer — deferred.
    ScoreMode scoreMode() const override { return ScoreMode::COMPLETE; }

protected:
    // Protected ctor; Java makes it package-private. Callers use `create`.
    explicit TopScoreDocCollector(int numHits);

    // Per-leaf state touched by the nested LeafCollector. In single-segment
    // cpp-lusearch these are instance members directly (Java stores them
    // on the outer class because inner classes can see them).
    std::shared_ptr<ScoreDoc>  pqTop_;           // cached top of pq_
    int                        docBase_;         // 0 in cpp-lusearch
    float                      minCompetitiveScore_;  // always 0 in Phase δ

    friend class SimpleTopScoreDocLeafCollector;  // defined in .cpp
};

}  // namespace lucene

#endif
