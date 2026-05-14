#ifndef CPP_COMMON_LUCENE_SCORER_HPP
#define CPP_COMMON_LUCENE_SCORER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.Scorer.
// Abstract — a per-leaf document scorer that implements DocIdSetIterator
// access via iterator().

#include "DocIdSetIterator.hpp"
#include <memory>
#include <utility>

namespace lucene {

class Weight;  // forward

class Scorer {
public:
    explicit Scorer(std::shared_ptr<Weight> weight) : weight_(std::move(weight)) {}
    virtual ~Scorer() = default;

    // Current doc id. Forwards to iterator()->docID().
    virtual int docID() const;

    // The iterator driving doc advancement.
    virtual DocIdSetIterator& iterator() = 0;

    // Score for the current doc. Undefined before first nextDoc() or after
    // NO_MORE_DOCS.
    virtual float score() = 0;

    // ── Cold (Rule 2 defaults) ──
    // "Smoothing" score for docs matched by surrounding subscorers but not
    // this one. Used by phrase/boolean scorers; Phase γ's TermScorer overrides.
    virtual float smoothingScore(int /*docId*/) { return 0.0f; }

    // Block-max API used by BlockMaxConjunctionScorer; unreached in Phase γ.
    virtual int advanceShallow(int target) { return target; }
    virtual float getMaxScore(int /*upTo*/) { return 1.0f / 0.0f; /* +inf */ }
    virtual void setMinCompetitiveScore(float /*minScore*/) {}

    const std::shared_ptr<Weight>& getWeight() const { return weight_; }

protected:
    std::shared_ptr<Weight> weight_;
};

}  // namespace lucene

#endif
