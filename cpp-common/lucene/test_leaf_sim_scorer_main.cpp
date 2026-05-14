#include "LeafSimScorer.hpp"
#include "SimScorer.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

// Trivial SimScorer that returns freq + norm.
class AddScorer : public lucene::SimScorer {
public:
    float score(float freq, int64_t norm) override {
        return freq + static_cast<float>(norm);
    }
};

int main() {
    auto sim = std::make_shared<AddScorer>();

    // With needsScores=true: score() returns freq + norm via provider.
    lucene::LeafSimScorer ls(sim, [](int doc) -> uint8_t {
        return static_cast<uint8_t>(doc * 2);
    }, /*needsScores*/ true);

    float s = ls.score(/*doc*/ 5, /*freq*/ 3.0f);
    CHECK(s == 3.0f + 10.0f);

    // With needsScores=false: score() short-circuits to 0.
    lucene::LeafSimScorer ls2(sim, [](int) -> uint8_t { return 42; }, /*needsScores*/ false);
    CHECK(ls2.score(5, 3.0f) == 0.0f);

    // Null provider defaults to norm=0.
    lucene::LeafSimScorer ls3(sim, nullptr, /*needsScores*/ true);
    CHECK(ls3.score(5, 3.0f) == 3.0f);

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
