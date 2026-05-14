#include "TopScoreDocCollector.hpp"
#include "TopDocs.hpp"
#include <cstdio>
#include <memory>
#include <stdexcept>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // create(numHits) rejects non-positive numHits.
    bool threw = false;
    try {
        lucene::TopScoreDocCollector::create(0);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);

    threw = false;
    try {
        lucene::TopScoreDocCollector::create(-5);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);

    // Valid collector.
    auto col = lucene::TopScoreDocCollector::create(10);
    CHECK(col != nullptr);
    CHECK(col->getTotalHits() == 0);
    CHECK(col->scoreMode() == lucene::ScoreMode::COMPLETE);

    // topDocs() on an empty collector returns zero-length scoreDocs with
    // totalHits=0.
    lucene::TopDocs td = col->topDocs();
    CHECK(td.totalHits.value == 0);
    CHECK(td.scoreDocs.empty());

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
