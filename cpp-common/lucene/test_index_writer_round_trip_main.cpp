// Phase 7 Task 6 — test_index_writer_round_trip_main.cpp
//
// Phase 7 EXIT GATE integration test.
//
// Drive 5 documents through IndexWriter::addDocument across TWO commits
// (multi-segment), then reopen via cpplusearch::DirectoryReader and assert:
//   - numDocs == 5
//   - both _0.* and _1.* segment files present on disk
//   - only one segments_N file (older deleted by IndexFileDeleter)
//   - stored fields, term/posting lists, and norms all match the input
//
// Index layout after two commits:
//   _0.si  _0.fnm  _0_Lucene90_0.tim/.tip/.tmd/.doc  _0_Lucene90_0.fdt/.fdx/.fdm  _0.nvd/.nvm
//   _1.si  _1.fnm  _1_Lucene90_0.tim/.tip/.tmd/.doc  _1_Lucene90_0.fdt/.fdx/.fdm  _1.nvd/.nvm
//   segments_2

// ---- cpp-common write-side -----------------------------------------------
#include "index/IndexWriter.hpp"
#include "index/IndexWriterConfig.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/TextField.hpp"
#include "document/StringField.hpp"
#include "document/StoredField.hpp"

// ---- Store ----------------------------------------------------------------
#include "store/NIOFSDirectory.hpp"

// ---- cpp-common read-side includes (for verification) --------------------
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "index/PostingsEnum.hpp"
#include "index/NumericDocValues.hpp"
#include "DocIdSetIterator.hpp"
#include "BytesRef.hpp"

// ---- cpplusearch DirectoryReader + LuceneTerms (Phase 3) -----------------
#include "DirectoryReader.hpp"
#include "LuceneTerms.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

namespace fs = std::filesystem;
using namespace lucene;
using namespace lucene::index;
using namespace lucene::store;
using namespace lucene::document;
using namespace lucene::analysis;
using namespace lucene::codecs::blocktree;

// =============================================================================
// Pass/fail counters
// =============================================================================

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char* name) {
  if (cond) { std::printf("  PASS  %s\n", name); ++g_pass; }
  else       { std::printf("  FAIL  %s\n", name); ++g_fail; }
}

// =============================================================================
// Synthetic document dataset (same 5 docs as Phase 5 exit gate)
// =============================================================================

struct Doc {
  std::string path;
  std::string contents;
};

static const std::vector<Doc> kDocs = {
  { "/doc0/alpha",   "hello world lucene search" },
  { "/doc1/beta",    "hello foo bar lucene" },
  { "/doc2/gamma",   "search engine cpp port" },
  { "/doc3/delta",   "lucene search index segment" },
  { "/doc4/epsilon", "world cpp index hello" },
};

// Build term -> sorted doc IDs from kDocs[field].
static std::map<std::string, std::vector<int>>
buildTermIndex(const std::string& field) {
  std::map<std::string, std::vector<int>> termDocs;
  for (int i = 0; i < static_cast<int>(kDocs.size()); ++i) {
    const std::string& text = (field == "path") ? kDocs[i].path : kDocs[i].contents;
    std::istringstream ss(text);
    std::string tok;
    std::set<std::string> seen;
    while (ss >> tok) {
      if (seen.insert(tok).second) {
        termDocs[tok].push_back(i);
      }
    }
  }
  return termDocs;
}

// =============================================================================
// main
// =============================================================================

int main(int argc, char** argv) {
  std::printf("=== test_index_writer_round_trip ===\n");

  std::string outDir = (argc > 1)
      ? argv[1]
      : (fs::temp_directory_path() / "cpp_phase7_round_trip").string();

  fs::remove_all(outDir);
  fs::create_directories(outDir);

  std::printf("\nWriting multi-segment index to: %s\n", outDir.c_str());

  // -------------------------------------------------------------------------
  // Phase 7 multi-commit write
  // -------------------------------------------------------------------------
  auto analyzer = std::make_shared<WhitespaceAnalyzer>();
  auto config   = std::make_shared<IndexWriterConfig>(analyzer);
  // Large buffer: flush ONLY on explicit commit(), never on addDocument.
  config->setMaxBufferedDocs(100);
  config->setCommitOnClose(false);

  auto directory = std::make_shared<NIOFSDirectory>(outDir);

  int64_t gen1 = -1;
  int64_t gen2 = -1;

  {
    IndexWriter writer(directory, config);

    // Build all 5 documents.
    std::vector<Document> docs;
    docs.reserve(5);
    for (int i = 0; i < 5; ++i) {
      Document doc;
      doc.add(std::make_shared<StringField>("path", kDocs[i].path, /*stored=*/true));
      doc.add(std::make_shared<TextField>("contents", kDocs[i].contents, /*stored=*/true));
      docs.push_back(std::move(doc));
    }

    // Commit batch 1: docs 0, 1, 2  → segment _0
    for (int i = 0; i < 3; ++i) writer.addDocument(docs[i]);
    gen1 = writer.commit();
    std::printf("After commit 1: generation=%lld\n", (long long)gen1);
    check(gen1 >= 1, "commit1 generation >= 1");

    // Commit batch 2: docs 3, 4  → segment _1
    for (int i = 3; i < 5; ++i) writer.addDocument(docs[i]);
    gen2 = writer.commit();
    std::printf("After commit 2: generation=%lld\n", (long long)gen2);
    check(gen2 > gen1, "commit2 generation > commit1 generation");

    writer.close();
  }

  // -------------------------------------------------------------------------
  // Disk-level assertions
  // -------------------------------------------------------------------------
  std::printf("\n--- Directory contents ---\n");
  std::vector<std::string> allFiles = directory->listAll();
  std::sort(allFiles.begin(), allFiles.end());
  for (const auto& f : allFiles) std::printf("  %s\n", f.c_str());

  bool has_seg0 = std::any_of(allFiles.begin(), allFiles.end(),
      [](const std::string& f){ return f.size() >= 2 && f[0] == '_' && f[1] == '0'; });
  bool has_seg1 = std::any_of(allFiles.begin(), allFiles.end(),
      [](const std::string& f){ return f.size() >= 2 && f[0] == '_' && f[1] == '1'; });
  int seg_file_count = static_cast<int>(std::count_if(allFiles.begin(), allFiles.end(),
      [](const std::string& f){ return f.rfind("segments_", 0) == 0; }));

  check(has_seg0, "segment _0 files exist on disk");
  check(has_seg1, "segment _1 files exist on disk");
  check(seg_file_count == 1, "only one segments_N file (older generation deleted)");

  // Confirm the surviving segments_N is the latest generation.
  std::string expectedSegmentsN = "segments_" + std::to_string(gen2);
  bool hasLatest = std::any_of(allFiles.begin(), allFiles.end(),
      [&](const std::string& f){ return f == expectedSegmentsN; });
  check(hasLatest, "latest segments_N file present");

  // -------------------------------------------------------------------------
  // Open via cpplusearch::DirectoryReader (Phase 3 path).
  // Uses the IndexWriter overload (commit() already called, writer closed).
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
  check(reader->numDocs() == 5, "numDocs == 5");

  const auto& leaves = reader->leaves();
  check(leaves.size() == 2, "two segments (leaves)");

  // -------------------------------------------------------------------------
  // Stored fields — all 5 docs across both segments
  // -------------------------------------------------------------------------
  std::printf("\n  [stored fields]\n");
  for (int i = 0; i < 5; ++i) {
    auto path     = reader->storedField(i, "path");
    auto contents = reader->storedField(i, "contents");

    char name[64];
    std::snprintf(name, sizeof(name), "doc%d: path stored", i);
    check(path.has_value() && path.value() == kDocs[i].path, name);
    std::snprintf(name, sizeof(name), "doc%d: contents stored", i);
    check(contents.has_value() && contents.value() == kDocs[i].contents, name);
  }

  // -------------------------------------------------------------------------
  // Terms / postings verification — contents field across all segments
  // -------------------------------------------------------------------------
  std::printf("\n  [terms / postings — contents field]\n");

  // Build expected global docID → term map using the full kDocs list.
  auto contentsExpected = buildTermIndex("contents");

  // Collect all terms and their global doc lists by iterating each leaf.
  std::map<std::string, std::vector<int>> readTerms;
  const auto& docBases = reader->docBases();

  for (size_t si = 0; si < leaves.size(); ++si) {
    auto seg    = leaves[si];
    int  base   = docBases[si];

    auto termsObj = seg->terms("contents");
    if (!termsObj) continue;

    auto luceneTerms = std::dynamic_pointer_cast<cpplusearch::LuceneTerms>(termsObj);
    if (!luceneTerms) continue;

    auto fr = luceneTerms->rawField();
    auto te = fr->iterator();
    if (!te) continue;

    auto ste = std::dynamic_pointer_cast<SegmentTermsEnum>(te);
    if (!ste) continue;

    while (true) {
      const BytesRef* br = ste->next();
      if (!br) break;
      std::string term = br->utf8ToString();
      auto pe = ste->postings(nullptr, PostingsEnum::FREQS);
      while (true) {
        int d = pe->nextDoc();
        if (d == DocIdSetIterator::NO_MORE_DOCS) break;
        readTerms[term].push_back(base + d);
      }
    }
  }

  // Sort each doc list (merge order of segments).
  for (auto& [t, docs] : readTerms) std::sort(docs.begin(), docs.end());

  check(readTerms.size() == contentsExpected.size(), "contents: term count matches");

  int termMismatches = 0;
  for (const auto& [t, expectedDocs] : contentsExpected) {
    auto it = readTerms.find(t);
    if (it == readTerms.end()) {
      ++termMismatches;
      std::printf("    MISSING term '%s'\n", t.c_str());
    } else if (it->second != expectedDocs) {
      ++termMismatches;
      std::printf("    DIFF term '%s': expected [", t.c_str());
      for (int d : expectedDocs) std::printf("%d ", d);
      std::printf("] got [");
      for (int d : it->second) std::printf("%d ", d);
      std::printf("]\n");
    }
  }
  {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "contents: all %zu term/posting lists correct",
                  contentsExpected.size());
    check(termMismatches == 0, buf);
  }

  // -------------------------------------------------------------------------
  // Norms verification — contents field, all 5 docs
  // -------------------------------------------------------------------------
  std::printf("\n  [norms — contents field]\n");
  bool normsOk = true;
  for (size_t si = 0; si < leaves.size(); ++si) {
    auto seg = leaves[si];
    int  localMax = seg->maxDoc();
    for (int d = 0; d < localMax; ++d) {
      uint8_t norm = seg->normForDoc("contents", d);
      if (norm == 0) {
        normsOk = false;
        std::printf("    DIFF seg%zu doc%d: norm == 0\n", si, d);
      }
    }
  }
  check(normsOk, "contents: all 5 norms non-zero (across both segments)");

  // Cleanup.
  if (argc <= 1) {
    fs::remove_all(outDir);
  }

  std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
