#ifndef CPP_COMMON_LUCENE_SIM_SCORER_HPP
#define CPP_COMMON_LUCENE_SIM_SCORER_HPP

// Mirrors Apache Lucene 9.7.0 Similarity.SimScorer (nested in Similarity.java).
// Abstract scorer — concrete subclasses (e.g. BM25Scorer) supply the formula.

#include <cstdint>

namespace lucene {

class SimScorer {
public:
    virtual ~SimScorer() = default;

    // Score a single (freq, norm) pair for the current doc.
    // freq is the term frequency in this doc; norm is the encoded norm byte
    // (passed as int64_t to match Java's signature; only the low 8 bits matter).
    virtual float score(float freq, int64_t norm) = 0;
};

}  // namespace lucene

#endif
