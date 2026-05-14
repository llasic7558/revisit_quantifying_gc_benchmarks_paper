// Phase 8 Task 4 — test_cpp_luindex_smoke_main.cpp
//
// Phase 8 EXIT GATE: invoke cppluindex::runLuindex() on the tiny_corpus.txt
// fixture, then open the resulting directory via cpplusearch::DirectoryReader
// and assert:
//   - docCount == 8 (one per fixture line)
//   - numDocs == 8
//   - stored "path" field is non-empty for every doc
//   - at least one term in "contents" field with docFreq >= 1

// ---- cpp-luindex write side ------------------------------------------------
#include "Luindex.hpp"

// ---- cpp-lusearch read side ------------------------------------------------
#include "DirectoryReader.hpp"
#include "LuceneTerms.hpp"

// ---- cpp-common read-side (for term iteration) ----------------------------
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "index/PostingsEnum.hpp"
#include "DocIdSetIterator.hpp"
#include "BytesRef.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

namespace fs = std::filesystem;

// =============================================================================
// Pass/fail counters
// =============================================================================

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const std::string& name) {
    if (cond) {
        std::printf("  PASS  %s\n", name.c_str());
        ++g_pass;
    } else {
        std::printf("  FAIL  %s\n", name.c_str());
        ++g_fail;
    }
}

// =============================================================================
// main
// =============================================================================

int main(int argc, char** argv) {
    std::printf("=== test_cpp_luindex_smoke ===\n");

    // Fixture: passed as arg[1] or default to sibling test_fixtures/tiny_corpus.txt
    std::string fixturePath = (argc > 1)
        ? argv[1]
        : (fs::path(__FILE__).parent_path() / "test_fixtures" / "tiny_corpus.txt").string();

    std::printf("\nFixture: %s\n", fixturePath.c_str());

    // Output directory: fresh temp dir
    std::string outDir = (fs::temp_directory_path() / "cpp_phase8_smoke").string();
    fs::remove_all(outDir);
    fs::create_directories(outDir);

    std::printf("Index dir: %s\n\n", outDir.c_str());

    // -------------------------------------------------------------------------
    // Phase 8 EXIT GATE: run the indexer
    // -------------------------------------------------------------------------
    cppluindex::LuindexOptions opts;
    opts.inputFiles  = { fixturePath };
    opts.outputDir   = outDir;
    opts.iterations  = 1;

    static const int64_t kExpectedDocs = 8;  // 8 lines in tiny_corpus.txt

    int64_t docCount = -1;
    try {
        docCount = cppluindex::runLuindex(opts);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  [ERROR] runLuindex threw: %s\n", e.what());
        std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail + 1);
        return 1;
    }

    std::printf("runLuindex returned docCount=%lld (expected %lld)\n",
                (long long)docCount, (long long)kExpectedDocs);

    check(docCount > 0,              "runLuindex: docCount > 0");
    check(docCount == kExpectedDocs, "runLuindex: docCount == " + std::to_string(kExpectedDocs));

    // -------------------------------------------------------------------------
    // Open via cpplusearch::DirectoryReader
    // -------------------------------------------------------------------------
    std::printf("\n--- Verification via cpplusearch::DirectoryReader ---\n");

    std::shared_ptr<cpplusearch::DirectoryReader> reader;
    try {
        reader = cpplusearch::DirectoryReader::open(outDir);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  [ERROR] DirectoryReader::open threw: %s\n", e.what());
        std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail + 1);
        return 1;
    }

    check(reader != nullptr, "DirectoryReader::open returned non-null");
    if (!reader) {
        std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
        return 1;
    }

    check(reader->numDocs() == (int)docCount,
          "numDocs == docCount (" + std::to_string(docCount) + ")");

    // -------------------------------------------------------------------------
    // Stored fields: "path" must be non-empty for every doc
    // Note: "contents" field is NOT stored by Luindex (stored=false), so we
    // only check "path".
    // -------------------------------------------------------------------------
    std::printf("\n  [stored fields — path]\n");

    bool allPathsOk = true;
    for (int i = 0; i < (int)docCount; ++i) {
        auto path = reader->storedField(i, "path");
        if (!path.has_value() || path->empty()) {
            allPathsOk = false;
            std::printf("    FAIL  doc%d: missing or empty 'path'\n", i);
        } else {
            std::printf("    doc%d  path='%s'\n", i, path->c_str());
        }
    }
    check(allPathsOk, "all docs have non-empty stored 'path' field");

    // -------------------------------------------------------------------------
    // Terms / postings: iterate "contents" field across all leaves.
    // Assert at least one term is found with at least one posting.
    // -------------------------------------------------------------------------
    std::printf("\n  [terms / postings — contents field]\n");

    using namespace lucene::codecs::blocktree;
    using namespace lucene;

    int totalTermCount   = 0;
    int totalPostingHits = 0;

    const auto& leaves   = reader->leaves();
    const auto& docBases = reader->docBases();

    for (size_t si = 0; si < leaves.size(); ++si) {
        auto seg  = leaves[si];
        int  base = docBases[si];

        auto termsObj = seg->terms("contents");
        if (!termsObj) {
            std::printf("    seg%zu: no 'contents' field (skip)\n", (size_t)si);
            continue;
        }

        auto luceneTerms = std::dynamic_pointer_cast<cpplusearch::LuceneTerms>(termsObj);
        if (!luceneTerms) {
            std::printf("    seg%zu: terms not LuceneTerms (skip)\n", (size_t)si);
            continue;
        }

        auto fr = luceneTerms->rawField();
        auto te = fr->iterator();
        if (!te) {
            std::printf("    seg%zu: null iterator (skip)\n", (size_t)si);
            continue;
        }

        auto ste = std::dynamic_pointer_cast<SegmentTermsEnum>(te);
        if (!ste) {
            std::printf("    seg%zu: not SegmentTermsEnum (skip)\n", (size_t)si);
            continue;
        }

        int segTerms = 0;
        while (true) {
            const BytesRef* br = ste->next();
            if (!br) break;
            ++segTerms;
            ++totalTermCount;

            auto pe = ste->postings(nullptr, index::PostingsEnum::FREQS);
            while (true) {
                int d = pe->nextDoc();
                if (d == DocIdSetIterator::NO_MORE_DOCS) break;
                ++totalPostingHits;
                (void)base;  // global docID = base + d (not needed for count)
            }
        }
        std::printf("    seg%zu: %d terms\n", (size_t)si, segTerms);
    }

    std::printf("    total: %d terms, %d posting hits\n",
                totalTermCount, totalPostingHits);

    check(totalTermCount > 0,
          "contents field has at least one term across all segments");
    check(totalPostingHits >= (int)docCount,
          "posting hits >= docCount (every doc contributes at least one term)");

    // -------------------------------------------------------------------------
    // Cleanup: remove temp dir (keep if arg was supplied for inspection)
    // -------------------------------------------------------------------------
    if (argc <= 1) {
        fs::remove_all(outDir);
    }

    std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
