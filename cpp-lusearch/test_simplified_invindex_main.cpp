#include "SimplifiedInvIndex.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Path to c-luindex's small index. Test skips if not present; caller builds
    // the index via `cd c-luindex && ./luindex -s small`.
    std::string index_dir = "../c-luindex/index";
    if (!std::filesystem::exists(index_dir + "/index.bin")) {
        std::fprintf(stderr,
            "SKIP: c-luindex small index not found at %s/index.bin\n"
            "  Build it: (cd c-luindex && ./luindex -s small)\n", index_dir.c_str());
        return 0;  // pass as skip
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(index_dir);
    CHECK(idx != nullptr);
    CHECK(idx->numTerms() > 0);
    CHECK(idx->numDocs() > 0);
    CHECK(idx->sumTotalTermFreq() > 0);
    CHECK(idx->avgDocLength() > 0.0f);

    std::fprintf(stderr, "Loaded index: %d terms, %d docs, avgDocLength=%.2f\n",
                 idx->numTerms(), idx->numDocs(), idx->avgDocLength());

    // Lookup a term that should exist (DaCapo small Wikipedia sample — "anarchism" is in "anarchism")
    lucene::BytesRef search_term("anarchism");
    const cpplusearch::TermEntry* entry = idx->lookup(search_term);
    if (entry) {
        std::fprintf(stderr, "Found 'anarchism': %zu postings\n", entry->postings.size());
        CHECK(entry->postings.size() > 0);
    } else {
        std::fprintf(stderr, "'anarchism' not found (OK if corpus differs)\n");
    }

    // Lookup a term that should not exist
    lucene::BytesRef missing("zzzzzzzzz_not_a_real_term_qqq");
    CHECK(idx->lookup(missing) == nullptr);

    // Norms (may be absent)
    const auto* n = idx->norms();
    if (n) {
        CHECK(n->size() == static_cast<std::size_t>(idx->numDocs()));
        std::fprintf(stderr, "norms: %zu bytes\n", n->size());
    }

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
