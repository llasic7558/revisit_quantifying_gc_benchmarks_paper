#include "IndexSearcher.hpp"
#include "SegmentReader.hpp"
#include "SimplifiedInvIndex.hpp"
#include "TermQuery.hpp"
#include "BM25Similarity.hpp"
#include "LeafCollector.hpp"
#include "ScoreDoc.hpp"
#include "Term.hpp"
#include "TopDocs.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <sys/stat.h>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

class ListCollector : public lucene::LeafCollector {
public:
    void setScorer(lucene::Scorer& s) override { scorer_ = &s; }
    void collect(int doc) override {
        hits_.push_back(lucene::ScoreDoc(doc, scorer_->score()));
    }
    std::vector<lucene::ScoreDoc> hits_;
private:
    lucene::Scorer* scorer_ = nullptr;
};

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

    const cpplusearch::TermEntry* entry = nullptr;
    for (const auto& te : idx->allTerms()) {
        if (te.postings.size() >= 5) { entry = &te; break; }
    }
    if (!entry) {
        std::fprintf(stderr, "SKIP: no term\n");
        return 0;
    }

    auto tq = std::make_shared<cpplusearch::TermQuery>(
        lucene::Term("body", entry->term));

    ListCollector col;
    searcher.search(tq, col);

    CHECK(col.hits_.size() == entry->postings.size());
    for (const auto& h : col.hits_) {
        CHECK(h.doc >= 0);
        CHECK(h.score > 0.0f);
        CHECK(h.score < 100.0f);
    }

    // Missing term: zero hits.
    auto missing = std::make_shared<lucene::BytesRef>("zzznopesuch");
    auto tq_missing = std::make_shared<cpplusearch::TermQuery>(
        lucene::Term("body", missing));
    ListCollector col_missing;
    searcher.search(tq_missing, col_missing);
    CHECK(col_missing.hits_.empty());

    // Phase δ addition: exercise the TopDocs-returning overload.
    auto tq_topdocs = std::make_shared<cpplusearch::TermQuery>(
        lucene::Term("body", entry->term));
    lucene::TopDocs td = searcher.search(tq_topdocs, /*topN*/ 5);

    CHECK(td.totalHits.value == static_cast<int64_t>(entry->postings.size()));
    // When postings.size() >= 5, we get exactly 5 results; when less, we get
    // postings.size() results.
    size_t expected_returned = std::min<size_t>(entry->postings.size(), 5);
    CHECK(td.scoreDocs.size() == expected_returned);

    // Results are sorted score desc, docID asc on ties. Verify monotonicity.
    for (size_t i = 1; i < td.scoreDocs.size(); i++) {
        CHECK(td.scoreDocs[i - 1].score >= td.scoreDocs[i].score);
    }

    // Every returned score must be positive.
    for (const auto& sd : td.scoreDocs) {
        CHECK(sd.score > 0.0f);
        CHECK(sd.doc >= 0);
    }

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK (%zu hits for term \"%s\")\n",
                 col.hits_.size(), entry->term->utf8ToString().c_str());
    return 0;
}
