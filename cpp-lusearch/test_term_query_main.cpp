#include "TermQuery.hpp"
#include "IndexSearcher.hpp"
#include "SegmentReader.hpp"
#include "SimplifiedInvIndex.hpp"
#include "BM25Similarity.hpp"
#include "Term.hpp"
#include <cstdio>
#include <memory>
#include <sys/stat.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    const char* idx_path = "../c-luindex/index";
    struct stat st;
    if (stat(idx_path, &st) != 0) {
        std::fprintf(stderr, "SKIP: %s not present\n", idx_path);
        return 0;
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(idx_path);
    auto reader = std::make_shared<cpplusearch::SegmentReader>(idx);

    cpplusearch::IndexSearcher searcher(reader);
    searcher.setSimilarity(std::make_shared<lucene::BM25Similarity>());

    // Pick any term with postings.
    const cpplusearch::TermEntry* entry = nullptr;
    for (const auto& te : idx->allTerms()) {
        if (te.postings.size() >= 2) { entry = &te; break; }
    }
    if (!entry) {
        std::fprintf(stderr, "SKIP: no term\n");
        return 0;
    }

    auto tq = std::make_shared<cpplusearch::TermQuery>(lucene::Term("body", entry->term));
    auto weight = tq->createWeight(searcher, lucene::ScoreMode::COMPLETE, 1.0f);
    CHECK(weight != nullptr);

    auto scorer = weight->scorer(*reader);
    CHECK(scorer != nullptr);

    int scored = 0;
    int doc;
    while ((doc = scorer->iterator().nextDoc()) != lucene::DocIdSetIterator::NO_MORE_DOCS
            && scored < 3) {
        CHECK(doc >= 0);
        float s = scorer->score();
        CHECK(s > 0.0f);
        CHECK(s < 100.0f);
        scored++;
    }
    CHECK(scored >= 1);

    // Missing term → null scorer.
    auto missing = std::make_shared<lucene::BytesRef>("definitely-not-a-real-term-zzzqqqxx");
    auto tq_missing = std::make_shared<cpplusearch::TermQuery>(
        lucene::Term("body", missing));
    auto w_missing = tq_missing->createWeight(searcher, lucene::ScoreMode::COMPLETE, 1.0f);
    auto s_missing = w_missing->scorer(*reader);
    CHECK(s_missing == nullptr);

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK (%d docs scored)\n", scored);
    return 0;
}
