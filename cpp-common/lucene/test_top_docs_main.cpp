#include "TopDocs.hpp"
#include <cstdio>
#include <utility>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    lucene::TopDocs empty;
    CHECK(empty.totalHits.value == 0);
    CHECK(empty.scoreDocs.empty());

    std::vector<lucene::ScoreDoc> docs;
    docs.emplace_back(42, 3.5f);
    docs.emplace_back(7, 1.25f);

    lucene::TopDocs td(
        lucene::TotalHits(2, lucene::TotalHits::Relation::EQUAL_TO),
        std::move(docs));

    CHECK(td.totalHits.value == 2);
    CHECK(td.scoreDocs.size() == 2);
    CHECK(td.scoreDocs[0].doc == 42);
    CHECK(td.scoreDocs[0].score == 3.5f);
    CHECK(td.scoreDocs[1].doc == 7);

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
