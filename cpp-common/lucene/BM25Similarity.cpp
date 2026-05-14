#include "BM25Similarity.hpp"
#include "SmallFloat.hpp"
#include <cmath>
#include <memory>

namespace lucene {

// ── BM25Scorer ────────────────────────────────────────────────────────────

BM25Scorer::BM25Scorer(float weight, const std::array<float, 256>& cache)
    : weight_(weight), cache_(cache) {}

float BM25Scorer::score(float freq, int64_t norm) {
    // Lucene's rewritten BM25: weight - weight / (1 + freq * normInverse).
    // cache_[i] holds the normInverse precomputed for norm byte i.
    float normInverse = cache_[static_cast<std::size_t>(norm & 0xFFLL)];
    return weight_ - weight_ / (1.0f + freq * normInverse);
}

// ── BM25Similarity ────────────────────────────────────────────────────────

BM25Similarity::BM25Similarity() : k1_(1.2f), b_(0.75f) {}
BM25Similarity::BM25Similarity(float k1, float b) : k1_(k1), b_(b) {}

std::shared_ptr<SimScorer> BM25Similarity::scorer(
    float boost,
    const CollectionStatistics& cs,
    const std::vector<TermStatistics>& termStats)
{
    // avgDocLength = (float)((double)sumTotalTermFreq / docCount), matching
    // c-lusearch/index_reader.c's computation. docCount of 0 is undefined per
    // Lucene; guard to avoid division-by-zero in malformed test inputs.
    float avgDocLength = cs.docCount > 0
        ? static_cast<float>(static_cast<double>(cs.sumTotalTermFreq) /
                             static_cast<double>(cs.docCount))
        : 0.0f;

    // IDF: for single-term (Phase β), just the one term's contribution.
    // Lucene's idfExplain for multi-term sums contributions across termStats;
    // we mirror that so phrase queries (Phase γ) get correct scoring.
    float idf = 0.0f;
    for (const auto& ts : termStats) {
        double numerator = static_cast<double>(cs.docCount) -
                           static_cast<double>(ts.docFreq) + 0.5;
        double denominator = static_cast<double>(ts.docFreq) + 0.5;
        idf += std::log(1.0 + numerator / denominator);
    }

    float weight = boost * idf;

    // Precompute per-norm inverse cache.
    // cache[i] = 1 / (k1 * ((1 - b) + b * dl / avgDocLength))
    //   where dl = (float)SmallFloat.byte4ToInt(i)
    std::array<float, 256> cache;
    if (avgDocLength <= 0.0f) {
        // Degenerate; fill cache with 1/k1 so scoring doesn't NaN.
        for (std::size_t i = 0; i < 256; i++) cache[i] = 1.0f / k1_;
    } else {
        for (std::size_t i = 0; i < 256; i++) {
            float dl = static_cast<float>(
                SmallFloat::byte4ToInt(static_cast<uint8_t>(i)));
            cache[i] = 1.0f / (k1_ * ((1.0f - b_) + b_ * dl / avgDocLength));
        }
    }

    return std::make_shared<BM25Scorer>(weight, cache);
}

}  // namespace lucene
