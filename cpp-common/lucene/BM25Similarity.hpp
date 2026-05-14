#ifndef CPP_COMMON_LUCENE_BM25_SIMILARITY_HPP
#define CPP_COMMON_LUCENE_BM25_SIMILARITY_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/search/similarities/BM25Similarity.java
// BM25 formula matches benchmarks/c-lusearch/searcher.c (proven byte-identical vs Java).
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "Similarity.hpp"
#include <array>
#include <cstdint>
#include <memory>

namespace lucene {

class BM25Scorer : public SimScorer {
public:
    BM25Scorer(float weight, const std::array<float, 256>& cache);
    float score(float freq, int64_t norm) override;

private:
    float weight_;
    std::array<float, 256> cache_;  // per-norm inverse cache
};

class BM25Similarity : public Similarity {
public:
    BM25Similarity();
    BM25Similarity(float k1, float b);

    std::shared_ptr<SimScorer> scorer(
        float boost,
        const CollectionStatistics& collectionStats,
        const std::vector<TermStatistics>& termStats) override;

    float k1() const { return k1_; }
    float b() const { return b_; }

private:
    float k1_;
    float b_;
};

}  // namespace lucene

#endif
