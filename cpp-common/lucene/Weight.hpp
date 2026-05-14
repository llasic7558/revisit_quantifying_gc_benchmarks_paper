#ifndef CPP_COMMON_LUCENE_WEIGHT_HPP
#define CPP_COMMON_LUCENE_WEIGHT_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.Weight.
// Abstract — produced by Query::createWeight; yields per-leaf Scorers or
// BulkScorers. Nested DefaultBulkScorer is the fallback when a concrete
// Weight doesn't override bulkScorer().

#include "BulkScorer.hpp"
#include <memory>
#include <utility>

namespace cpplusearch { class LeafReader; }  // forward (Phase β)

namespace lucene {

class Query;
class Scorer;

// enable_shared_from_this so concrete subclasses (e.g. TermWeight) can
// construct Scorers that capture a shared_ptr<Weight> without a side-channel.
// Callers must hold the Weight via shared_ptr (IndexSearcher::createWeight
// returns shared_ptr<Weight>, so this is always satisfied).
class Weight : public std::enable_shared_from_this<Weight> {
public:
    explicit Weight(std::shared_ptr<Query> parentQuery)
        : parentQuery_(std::move(parentQuery)) {}
    virtual ~Weight() = default;

    // Per-leaf Scorer. Returns nullptr if the query has no matches in this leaf.
    virtual std::shared_ptr<Scorer> scorer(cpplusearch::LeafReader& reader) = 0;

    // Per-leaf BulkScorer. Default wraps scorer(...) in a DefaultBulkScorer.
    virtual std::shared_ptr<BulkScorer> bulkScorer(cpplusearch::LeafReader& reader);

    const std::shared_ptr<Query>& getQuery() const { return parentQuery_; }

protected:
    std::shared_ptr<Query> parentQuery_;
};

// Default BulkScorer: wraps a Scorer, forwards every matching doc to the
// collector. Mirrors Weight.DefaultBulkScorer in Lucene 9.7.0.
class DefaultBulkScorer : public BulkScorer {
public:
    explicit DefaultBulkScorer(std::shared_ptr<Scorer> scorer);

    DefaultBulkScorer(const DefaultBulkScorer&) = delete;
    DefaultBulkScorer& operator=(const DefaultBulkScorer&) = delete;

    int score(LeafCollector& collector, int min, int max) override;
    int64_t cost() const override;

private:
    std::shared_ptr<Scorer> scorer_;
    DocIdSetIterator* iterator_;  // non-owning; references scorer_->iterator()

    // Hot path: score docs in [currentDoc, max), ≡ Lucene's scoreRange.
    // Static so it can be unit-tested without constructing a Weight.
    static void scoreRange(
        LeafCollector& collector,
        DocIdSetIterator& iterator,
        int currentDoc,
        int end);
};

}  // namespace lucene

#endif
