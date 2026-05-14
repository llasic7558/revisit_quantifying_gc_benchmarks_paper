// Phase 3 Task 9 — Multi-segment IndexSearcher test.
//
// Opens the multi_segment test fixture via DirectoryReader and exercises
// IndexSearcher::search(Query, int) with TermQuery. Verifies that:
//   1. collectionStatistics sums across all 4 segments.
//   2. search("apple") returns 4 hits (one per segment), with globally-rebased
//      docIDs (0, 5, 10, 15).
//   3. search("zucchini") returns 3 hits (present in seg 1, 2, 3 → docIDs 5, 10, 15).
//
// Usage: cpp_lusearch_test_index_searcher_multi_segment <multi_segment_dir>

#include "DirectoryReader.hpp"
#include "IndexSearcher.hpp"
#include "Term.hpp"
#include "TermQuery.hpp"
#include "TopDocs.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include <memory>

static void die(const std::string& msg) {
    std::cerr << "FAIL: " << msg << "\n";
    std::exit(1);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        die("usage: test_index_searcher_multi_segment <index_dir>");
    }
    const std::string dir = argv[1];

    // --- Open DirectoryReader ---
    auto dr = cpplusearch::DirectoryReader::open(dir);
    if (!dr) die("DirectoryReader::open returned null");

    // 4 segments, 5 docs each.
    if (dr->leaves().size() != 4)
        die("expected 4 leaves, got " + std::to_string(dr->leaves().size()));
    if (dr->maxDoc() != 20)
        die("expected maxDoc=20, got " + std::to_string(dr->maxDoc()));

    // --- Construct IndexSearcher ---
    cpplusearch::IndexSearcher searcher(dr);

    // --- collectionStatistics: docCount + sumTTF should aggregate ---
    auto cs = searcher.collectionStatistics("contents");
    if (cs.maxDoc != 20)
        die("collectionStatistics: maxDoc should be 20, got " + std::to_string(cs.maxDoc));
    // Each segment has 5 docs indexed with 5 terms each → sumTTF = 100.
    // We just check it's > 0 and reasonable.
    if (cs.sumTotalTermFreq <= 0)
        die("collectionStatistics: sumTotalTermFreq should be > 0");

    // --- search("apple", 10): apple is in all 4 segments ---
    {
        auto q = std::make_shared<cpplusearch::TermQuery>(
            lucene::Term("contents", "apple"));
        lucene::TopDocs td = searcher.search(q, 10);

        if (td.totalHits.value != 4)
            die("apple: expected 4 hits, got " +
                std::to_string(td.totalHits.value));

        // Collect returned docIDs and sort for deterministic comparison.
        std::vector<int> docIds;
        docIds.reserve(td.scoreDocs.size());
        for (const auto& sd : td.scoreDocs) docIds.push_back(sd.doc);
        std::sort(docIds.begin(), docIds.end());

        // apple is doc 0 in seg0 (base 0),  doc 0 in seg1 (base 5),
        //           doc 0 in seg2 (base 10), doc 0 in seg3 (base 15).
        const std::vector<int> expected = {0, 5, 10, 15};
        if (docIds != expected) {
            std::cerr << "apple docIds:";
            for (int d : docIds) std::cerr << " " << d;
            std::cerr << "\n";
            die("apple: docID mismatch");
        }
        std::cout << "PASS apple: 4 hits with docIDs {0,5,10,15}\n";
    }

    // --- search("zucchini", 10): present in seg1 (doc0), seg2 (doc0), seg3 (doc0) ---
    // Expected global docIDs: 5, 10, 15
    {
        auto q = std::make_shared<cpplusearch::TermQuery>(
            lucene::Term("contents", "zucchini"));
        lucene::TopDocs td = searcher.search(q, 10);

        if (td.totalHits.value != 3)
            die("zucchini: expected 3 hits, got " +
                std::to_string(td.totalHits.value));

        std::vector<int> docIds;
        docIds.reserve(td.scoreDocs.size());
        for (const auto& sd : td.scoreDocs) docIds.push_back(sd.doc);
        std::sort(docIds.begin(), docIds.end());

        const std::vector<int> expected = {5, 10, 15};
        if (docIds != expected) {
            std::cerr << "zucchini docIds:";
            for (int d : docIds) std::cerr << " " << d;
            std::cerr << "\n";
            die("zucchini: docID mismatch");
        }
        std::cout << "PASS zucchini: 3 hits with docIDs {5,10,15}\n";
    }

    // --- search("elderberry", 10): present in seg0 (doc1), seg1 (doc1), seg2 (doc1), seg3 (doc1) ---
    // Wait — check the fixture. seg0 doc1 = elderberry. seg1: elderberry is doc1 (base 5) → 6.
    // seg2: elderberry is doc1 (base 10) → 11. seg3: elderberry is doc1 (base 15) → 16.
    {
        auto q = std::make_shared<cpplusearch::TermQuery>(
            lucene::Term("contents", "elderberry"));
        lucene::TopDocs td = searcher.search(q, 10);

        if (td.totalHits.value != 4)
            die("elderberry: expected 4 hits, got " +
                std::to_string(td.totalHits.value));
        std::cout << "PASS elderberry: 4 hits\n";
    }

    // --- search for a term only in one segment ---
    // "yuzu" is in seg0 (doc4) and seg2 (doc0). Check from expected.txt:
    //   seg0: TERM _0 contents yuzu → doc=4  → global 4
    //   seg2: TERM _2 contents yuzu → doc=0  → global 10
    //   seg3: TERM _3 contents yuzu → doc=0  → global 15
    {
        auto q = std::make_shared<cpplusearch::TermQuery>(
            lucene::Term("contents", "yuzu"));
        lucene::TopDocs td = searcher.search(q, 10);
        // yuzu in seg0 doc4, seg2 doc0, seg3 doc0 → 3 hits
        if (td.totalHits.value != 3)
            die("yuzu: expected 3 hits, got " +
                std::to_string(td.totalHits.value));
        std::cout << "PASS yuzu: 3 hits\n";
    }

    std::cout << "ALL PASS\n";
    return 0;
}
