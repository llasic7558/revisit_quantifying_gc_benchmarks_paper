#include "TermScorer.hpp"
#include "SimplifiedInvIndex.hpp"
#include "PostingsEnum.hpp"
#include "SegmentReader.hpp"
#include "BM25Similarity.hpp"
#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include "LeafSimScorer.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sys/stat.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    const char* idx_path = "../c-luindex/index";
    struct stat st;
    if (stat(idx_path, &st) != 0) {
        std::fprintf(stderr, "SKIP: %s not present (run c-luindex first)\n", idx_path);
        return 0;
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(idx_path);
    auto reader = std::make_shared<cpplusearch::SegmentReader>(idx);

    // Find a term with >= 3 postings.
    const cpplusearch::TermEntry* entry = nullptr;
    for (const auto& te : idx->allTerms()) {
        if (te.postings.size() >= 3) { entry = &te; break; }
    }
    if (!entry) {
        std::fprintf(stderr, "SKIP: no term with >= 3 postings\n");
        return 0;
    }

    auto pe = std::make_shared<cpplusearch::SimplifiedInvIndexPostingsEnum>(entry);

    int64_t df  = static_cast<int64_t>(entry->postings.size());
    int64_t ttf = 0;
    for (const auto& p : entry->postings) ttf += p.termFreq;

    lucene::CollectionStatistics cs("body",
        idx->numDocs(), idx->numDocs(),
        idx->sumTotalTermFreq(), idx->sumTotalTermFreq());
    lucene::TermStatistics ts(entry->term, df, ttf);
    lucene::BM25Similarity sim;
    auto simScorer = sim.scorer(1.0f, cs, {ts});

    // LeafSimScorer bound to reader.normForDoc.
    auto leaf = std::make_shared<lucene::LeafSimScorer>(
        simScorer,
        [reader](int doc) -> uint8_t { return reader->normForDoc(doc); },
        /*needsScores*/ true);

    cpplusearch::TermScorer scorer(/*weight*/ nullptr, pe, leaf);

    // Walk at least 3 postings and confirm each score is positive + finite.
    int collected = 0;
    int doc;
    while ((doc = scorer.iterator().nextDoc()) != lucene::DocIdSetIterator::NO_MORE_DOCS
            && collected < 3) {
        int   freq = scorer.freq();
        float sc   = scorer.score();
        CHECK(freq >= 1);
        CHECK(sc > 0.0f);
        // sanity — scores shouldn't be wild (Phase β observed 0.4..0.6 for term "0").
        CHECK(sc < 100.0f);
        collected++;
    }
    CHECK(collected == 3);

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK (%d postings scored)\n", collected);
    return 0;
}
