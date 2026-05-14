#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    lucene::CollectionStatistics cs("body", 1000, 950, 500000, 250000);
    CHECK(cs.field == "body");
    CHECK(cs.maxDoc == 1000);
    CHECK(cs.docCount == 950);
    CHECK(cs.sumTotalTermFreq == 500000);
    CHECK(cs.sumDocFreq == 250000);

    auto term = std::make_shared<lucene::BytesRef>("lucene");
    lucene::TermStatistics ts(term, 42, 100);
    CHECK(ts.term.get() == term.get());
    CHECK(ts.docFreq == 42);
    CHECK(ts.totalTermFreq == 100);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
