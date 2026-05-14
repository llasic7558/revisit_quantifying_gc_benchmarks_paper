#include "HitQueue.hpp"
#include "ScoreDoc.hpp"
#include <cfloat>
#include <climits>
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Basic min-heap behavior without pre-populate.
    lucene::HitQueue q(3, /*prePopulate*/ false);
    CHECK(q.size() == 0);

    q.add(std::make_shared<lucene::ScoreDoc>(1, 5.0f));
    q.add(std::make_shared<lucene::ScoreDoc>(2, 3.0f));
    q.add(std::make_shared<lucene::ScoreDoc>(3, 4.0f));
    CHECK(q.size() == 3);

    // Top should be the lowest-score entry (doc=2, score=3.0).
    CHECK(q.top()->doc == 2);
    CHECK(q.top()->score == 3.0f);

    // Score-tie behavior: lower docID wins (higher docID is "less").
    lucene::HitQueue q2(3, false);
    q2.add(std::make_shared<lucene::ScoreDoc>(10, 5.0f));
    q2.add(std::make_shared<lucene::ScoreDoc>(20, 5.0f));
    q2.add(std::make_shared<lucene::ScoreDoc>(30, 5.0f));
    // Top is highest docID among tied scores.
    CHECK(q2.top()->doc == 30);

    // insertWithOverflow: pq already at capacity; a new better hit evicts
    // the current top.
    lucene::HitQueue q3(2, false);
    q3.add(std::make_shared<lucene::ScoreDoc>(1, 1.0f));
    q3.add(std::make_shared<lucene::ScoreDoc>(2, 2.0f));
    auto evicted = q3.insertWithOverflow(std::make_shared<lucene::ScoreDoc>(3, 3.0f));
    CHECK(evicted != nullptr);
    CHECK(evicted->doc == 1);  // doc=1 score=1.0 evicted
    CHECK(q3.size() == 2);
    CHECK(q3.top()->doc == 2);  // new top is doc=2 score=2.0

    // Pre-populate: heap is full with sentinels from the start.
    lucene::HitQueue pp(5, /*prePopulate*/ true);
    CHECK(pp.size() == 5);
    // Every sentinel has score=-inf.
    CHECK(pp.top()->doc == INT_MAX);
    CHECK(pp.top()->score < 0.0f);  // -infinity

    // Updating the top in place (Lucene's hot-path pattern).
    auto t = pp.top();
    t->doc = 42;
    t->score = 1.5f;
    auto newTop = pp.updateTop();
    // After bumping that sentinel to (42, 1.5), it's still "less" than the
    // other four -inf sentinels? NO: score 1.5 > -inf, so the mutated
    // sentinel is no longer "less"; the other sentinels (still -inf) are.
    // updateTop sifts the mutated top down and returns the new top, which
    // should still be a -inf sentinel.
    CHECK(newTop->score < 0.0f);  // another sentinel still dominates

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
