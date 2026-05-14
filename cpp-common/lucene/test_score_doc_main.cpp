#include "ScoreDoc.hpp"
#include "ScoreMode.hpp"
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    lucene::ScoreDoc a;
    CHECK(a.doc == 0);
    CHECK(a.score == 0.0f);
    CHECK(a.shardIndex == -1);

    lucene::ScoreDoc b(42, 1.5f);
    CHECK(b.doc == 42);
    CHECK(b.score == 1.5f);
    CHECK(b.shardIndex == -1);

    lucene::ScoreDoc c(7, 0.25f, 3);
    CHECK(c.shardIndex == 3);

    CHECK(lucene::needsScores(lucene::ScoreMode::COMPLETE));
    CHECK(lucene::needsScores(lucene::ScoreMode::TOP_SCORES));
    CHECK(!lucene::needsScores(lucene::ScoreMode::COMPLETE_NO_SCORES));

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
