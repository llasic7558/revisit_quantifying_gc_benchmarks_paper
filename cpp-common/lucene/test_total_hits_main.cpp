#include "TotalHits.hpp"
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    lucene::TotalHits a;
    CHECK(a.value == 0);
    CHECK(a.relation == lucene::TotalHits::Relation::EQUAL_TO);

    lucene::TotalHits b(42, lucene::TotalHits::Relation::EQUAL_TO);
    CHECK(b.value == 42);

    lucene::TotalHits c(100, lucene::TotalHits::Relation::GREATER_THAN_OR_EQUAL_TO);
    CHECK(c.relation == lucene::TotalHits::Relation::GREATER_THAN_OR_EQUAL_TO);

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
