#include "TermStates.hpp"
#include "SegmentReader.hpp"
#include "SimplifiedInvIndex.hpp"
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
    cpplusearch::SegmentReader reader(idx);

    const cpplusearch::TermEntry* entry = nullptr;
    for (const auto& te : idx->allTerms()) {
        if (te.postings.size() >= 2) { entry = &te; break; }
    }
    if (!entry) {
        std::fprintf(stderr, "SKIP: no term found\n");
        return 0;
    }

    lucene::Term t("body", entry->term);
    auto ts = cpplusearch::TermStates::build(reader, t, /*needsScores*/ true);

    int64_t expected_df = static_cast<int64_t>(entry->postings.size());
    int64_t expected_ttf = 0;
    for (const auto& p : entry->postings) expected_ttf += p.termFreq;

    CHECK(ts->docFreq()       == expected_df);
    CHECK(ts->totalTermFreq() == expected_ttf);

    // Missing term → docFreq 0, ttf 0.
    auto missing_bytes = std::make_shared<lucene::BytesRef>("definitely-not-a-real-term-zzzqqqxx");
    lucene::Term missing("body", missing_bytes);
    auto ts2 = cpplusearch::TermStates::build(reader, missing, /*needsScores*/ true);
    CHECK(ts2->docFreq() == 0);
    CHECK(ts2->totalTermFreq() == 0);

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
