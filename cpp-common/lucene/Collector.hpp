#ifndef CPP_COMMON_LUCENE_COLLECTOR_HPP
#define CPP_COMMON_LUCENE_COLLECTOR_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.Collector.
// Abstract interface returning a LeafCollector per segment + declaring the
// ScoreMode it needs. Phase δ's concrete subclass: TopDocsCollector ←
// TopScoreDocCollector.

#include "ScoreMode.hpp"
#include <memory>

namespace cpplusearch { class LeafReader; }  // forward — Phase β / Phase 3

namespace lucene {

class LeafCollector;  // forward — Phase γ
class Weight;         // forward — Phase γ

class Collector {
public:
    virtual ~Collector() = default;

    // HOT — called once per leaf. Returns a LeafCollector configured for
    // `leaf` with an optional docBase offset for multi-segment rebasing.
    // docBase defaults to 0 (single-segment / legacy path).
    // The returned LeafCollector's lifetime is bounded by the search() call.
    virtual std::shared_ptr<LeafCollector> getLeafCollector(
        cpplusearch::LeafReader& leaf, int docBase = 0) = 0;

    // The ScoreMode this collector needs. BulkScorer chooses its path based
    // on needsScores() — Phase δ always uses COMPLETE.
    virtual ScoreMode scoreMode() const = 0;

    // Default no-op; Lucene's Collector lets you access the Weight for
    // Weight::count shortcuts. Phase δ doesn't use this.
    virtual void setWeight(const std::shared_ptr<Weight>& /*weight*/) {}
};

}  // namespace lucene

#endif
