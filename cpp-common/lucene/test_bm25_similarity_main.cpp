#include "BM25Similarity.hpp"
#include "BytesRef.hpp"
#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Plausible stats for a Wikipedia-shaped corpus (matching c-luindex small).
    lucene::CollectionStatistics cs("body",
                                    /*maxDoc*/ 6000,
                                    /*docCount*/ 6000,
                                    /*sumTotalTermFreq*/ 13392584,
                                    /*sumDocFreq*/ 0);

    auto term = std::make_shared<lucene::BytesRef>("anarchism");
    // docFreq 41 (from Phase α smoke test: 'anarchism' had 41 postings in c-luindex small)
    std::vector<lucene::TermStatistics> termStats;
    termStats.emplace_back(term, /*docFreq*/ 41, /*totalTermFreq*/ 200);

    lucene::BM25Similarity sim;  // defaults k1=1.2, b=0.75
    auto scorer = sim.scorer(/*boost*/ 1.0f, cs, termStats);
    CHECK(scorer != nullptr);

    // Score a doc with freq=3, norm=127 (mid-range encoded length).
    float s = scorer->score(3.0f, 127);
    std::fprintf(stderr, "Score(freq=3, norm=127) = %.4f\n", s);
    // Plausibility: BM25 scores typically [0, 20] for real queries; this one
    // has idf ≈ log(1 + (6000-41+0.5)/(41+0.5)) ≈ log(146.7) ≈ 4.99. With freq=3
    // and a reasonable norm, the score should be in [0, 5].
    CHECK(s > 0.0f);
    CHECK(s < 10.0f);

    // freq=0 gives score=0 (weight - weight/(1 + 0) = 0).
    float s_zero = scorer->score(0.0f, 127);
    CHECK(std::fabs(s_zero) < 1e-6f);

    // Higher freq -> higher score (monotonic in freq).
    float s_low  = scorer->score(1.0f, 127);
    float s_high = scorer->score(10.0f, 127);
    CHECK(s_low < s_high);

    // All bytes work without crash.
    for (int b = 0; b < 256; b++) {
        float t = scorer->score(1.0f, static_cast<int64_t>(b));
        CHECK(t >= 0.0f);
        (void)t;
    }

    // Custom k1/b.
    lucene::BM25Similarity sim2(2.0f, 0.5f);
    auto scorer2 = sim2.scorer(1.0f, cs, termStats);
    float s2 = scorer2->score(3.0f, 127);
    // Different params → different score.
    CHECK(std::fabs(s2 - s) > 1e-4f);
    std::fprintf(stderr, "Score with k1=2.0, b=0.5: %.4f (default: %.4f)\n", s2, s);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
