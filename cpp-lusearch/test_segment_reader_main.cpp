#include "SegmentReader.hpp"
#include "SimplifiedInvIndex.hpp"
#include "Terms.hpp"
#include "PostingsEnum.hpp"
#include "BytesRef.hpp"
#include "Term.hpp"
#include <cstdio>
#include <filesystem>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    std::string index_dir = "../c-luindex/index";
    if (!std::filesystem::exists(index_dir + "/index.bin")) {
        std::fprintf(stderr, "SKIP: c-luindex small index not found\n");
        return 0;
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(index_dir);
    auto reader = std::make_shared<cpplusearch::SegmentReader>(idx);

    CHECK(reader->numDocs() == idx->numDocs());
    CHECK(reader->maxDoc() == idx->numDocs());

    // Virtual dispatch through IndexReader base.
    std::shared_ptr<cpplusearch::IndexReader> base = reader;
    CHECK(base->numDocs() == idx->numDocs());

    // docFreq + totalTermFreq for a known term ('anarchism' → 41 postings from Phase α).
    lucene::Term t("body", "anarchism");
    int64_t df = reader->docFreq(t);
    int64_t ttf = reader->totalTermFreq(t);
    std::fprintf(stderr, "docFreq('anarchism') = %lld, totalTermFreq = %lld\n",
                 static_cast<long long>(df), static_cast<long long>(ttf));
    if (df > 0) {
        // Real-data case: TTF should be ≥ docFreq (each doc contributes ≥ 1).
        CHECK(ttf >= df);
    }

    // Unknown term returns 0.
    lucene::Term miss("body", "zzzz_definitely_not_a_real_term_qqq");
    CHECK(reader->docFreq(miss) == 0);
    CHECK(reader->totalTermFreq(miss) == 0);

    // terms("body") returns the cached Terms instance.
    auto t1 = reader->terms("body");
    auto t2 = reader->terms("body");
    CHECK(t1 != nullptr);
    CHECK(t1.get() == t2.get());  // cached

    // normForDoc returns the encoded byte (should be within the norms buffer).
    uint8_t n0 = reader->normForDoc(0);
    std::fprintf(stderr, "norm for doc 0 = %u\n", static_cast<unsigned>(n0));
    // No assertion on the value itself — depends on corpus — but must not crash.

    // Out-of-range doc_id returns 0 (sentinel).
    CHECK(reader->normForDoc(-1) == 0);
    CHECK(reader->normForDoc(999999999) == 0);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
