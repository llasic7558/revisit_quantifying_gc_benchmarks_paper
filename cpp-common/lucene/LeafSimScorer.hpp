#ifndef CPP_COMMON_LUCENE_LEAF_SIM_SCORER_HPP
#define CPP_COMMON_LUCENE_LEAF_SIM_SCORER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.LeafSimScorer.
// Concrete glue: calls SimScorer.score(freq, norm) where norm is looked up
// per-doc. The Java class reads a NumericDocValues for norms; we accept a
// std::function<uint8_t(int)> so cpp-common doesn't depend on cpplusearch.

#include "SimScorer.hpp"
#include <cstdint>
#include <functional>
#include <memory>

namespace lucene {

class LeafSimScorer {
public:
    // normsProvider is called per-doc to retrieve the encoded norm byte. If
    // the reader has no norms (norms are absent), pass a provider that
    // returns 0 uniformly — BM25Scorer handles that via the LENGTH_TABLE[0]
    // entry (avgDocLength normalized).
    LeafSimScorer(
        std::shared_ptr<SimScorer> simScorer,
        std::function<uint8_t(int)> normsProvider,
        bool needsScores);

    // Score the given doc with the given term frequency. If needsScores was
    // false, returns 0.0f without consulting the scorer (matches Java).
    float score(int doc, float freq);

    // Accessor — TermScorer's impacts-enum integration uses this.
    const std::shared_ptr<SimScorer>& getSimScorer() const { return simScorer_; }

private:
    std::shared_ptr<SimScorer>         simScorer_;
    std::function<uint8_t(int)>        normsProvider_;
    bool                               needsScores_;
};

}  // namespace lucene

#endif
