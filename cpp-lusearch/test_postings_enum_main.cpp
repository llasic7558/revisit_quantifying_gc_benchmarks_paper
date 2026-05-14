#include "PostingsEnum.hpp"
#include "SimplifiedInvIndex.hpp"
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

    // Pick a term that is guaranteed to exist in the Wikipedia sample.
    lucene::BytesRef search("anarchism");
    const cpplusearch::TermEntry* entry = idx->lookup(search);
    if (!entry) {
        std::fprintf(stderr, "SKIP: term 'anarchism' not in index\n");
        return 0;
    }

    // --- docId() starts at -1 ---
    auto pe = std::make_shared<cpplusearch::SimplifiedInvIndexPostingsEnum>(entry);
    CHECK(pe->docId() == -1);

    // --- iterate through all postings ---
    int prev_doc = -1;
    int64_t walked = 0;
    int doc;
    while ((doc = pe->nextDoc()) != cpplusearch::PostingsEnum::NO_MORE_DOCS) {
        CHECK(doc > prev_doc);          // docIds must be strictly ascending
        CHECK(pe->freq() >= 1);
        CHECK(pe->docId() == doc);
        prev_doc = doc;
        ++walked;
    }

    // --- after exhaustion ---
    CHECK(pe->docId() == cpplusearch::PostingsEnum::NO_MORE_DOCS);
    CHECK(pe->cost() == static_cast<int64_t>(entry->postings.size()));
    CHECK(walked == static_cast<int64_t>(entry->postings.size()));

    // --- abstract base pointer dispatch ---
    auto pe2 = std::make_shared<cpplusearch::SimplifiedInvIndexPostingsEnum>(entry);
    std::shared_ptr<cpplusearch::PostingsEnum> base = pe2;
    CHECK(base->docId() == -1);
    base->nextDoc();
    CHECK(base->docId() >= 0);

    // --- nullptr for missing term ---
    lucene::BytesRef missing("zzzzzz_not_real_term_xyz");
    const cpplusearch::TermEntry* e2 = idx->lookup(missing);
    CHECK(e2 == nullptr);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK (walked %lld postings for 'anarchism')\n",
                 static_cast<long long>(walked));
    return 0;
}
