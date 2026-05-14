#include "Terms.hpp"
#include "SimplifiedInvIndex.hpp"
#include "PostingsEnum.hpp"
#include "BytesRef.hpp"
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
    auto terms = std::make_shared<cpplusearch::SimplifiedInvIndexTerms>(idx);

    CHECK(terms->size() == idx->numTerms());
    CHECK(terms->getSumTotalTermFreq() == idx->sumTotalTermFreq());

    // Virtual dispatch check — Terms is abstract; make sure we're calling through the vtable.
    std::shared_ptr<cpplusearch::Terms> base = terms;
    CHECK(base->size() == idx->numTerms());

    // Lookup an existing term (corpus-dependent; "anarchism" is a safe bet in DaCapo's Wikipedia sample)
    lucene::BytesRef search("anarchism");
    auto pe = base->postings(search);
    if (pe) {
        std::fprintf(stderr, "Terms::postings returned a PostingsEnum for 'anarchism'\n");
    }

    // Non-existent term: returns nullptr
    lucene::BytesRef missing("zzzzzz_not_real_term_xyz");
    auto pe2 = base->postings(missing);
    CHECK(pe2 == nullptr);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
