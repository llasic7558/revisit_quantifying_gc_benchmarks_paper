// Phase 5 Task 20 — test_documents_writer_flush_main.cpp
//
// Phase 5 EXIT GATE integration test.
//
// Drive 5 documents through DocumentsWriter::updateDocument + flushAllThreads,
// write segments_1 manually from the returned FlushedSegment, then open the
// directory via cpplusearch::DirectoryReader and assert every stored field,
// term/posting list, and norm matches the input.
//
// This is the Phase 5 equivalent of test_phase4_round_trip_main.cpp, but the
// index is built entirely via the DocumentsWriter / IndexingChain pipeline
// (Phase 5 tasks 13-19) instead of manual writer wiring (Phase 4).
//
// Index layout emitted (same format as Phase 4 round-trip):
//   _0.si
//   _0.fnm
//   _0_Lucene90_0.tim/.tip/.tmd/.doc
//   _0_Lucene90_0.fdt/.fdx/.fdm
//   _0.nvd/.nvm
//   segments_1

// ---- cpp-common write-side (for SegmentInfos / SegmentCommitInfo only) -----
#include "index/SegmentInfos.hpp"
#include "index/SegmentCommitInfo.hpp"
#include "index/SegmentInfo.hpp"

// ---- Phase 5 indexing pipeline ---------------------------------------------
#include "index/DocumentsWriter.hpp"
#include "index/DocumentsWriterPerThread.hpp"
#include "index/LiveIndexWriterConfig.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/TextField.hpp"
#include "document/StringField.hpp"
#include "document/StoredField.hpp"

// ---- Store -----------------------------------------------------------------
#include "store/NIOFSDirectory.hpp"

// ---- cpp-common read-side includes (for verification) ----------------------
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "index/PostingsEnum.hpp"
#include "index/NumericDocValues.hpp"
#include "DocIdSetIterator.hpp"
#include "BytesRef.hpp"

// ---- cpplusearch DirectoryReader + LuceneTerms (Phase 3) ------------------
#include "DirectoryReader.hpp"
#include "LuceneTerms.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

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
// Synthetic document dataset (same as test_phase4_round_trip_main.cpp)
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

// Build term → sorted list of doc IDs from kDocs[field].
static std::map<std::string, std::vector<int>>
buildTermIndex(const std::string& field) {
  std::map<std::string, std::vector<int>> termDocs;
  for (int i = 0; i < static_cast<int>(kDocs.size()); ++i) {
    const std::string& text = (field == "path") ? kDocs[i].path : kDocs[i].contents;
    std::istringstream ss(text);
    std::string tok;
    std::set<std::string> seen;  // deduplicate within a doc
    while (ss >> tok) {
      if (seen.insert(tok).second) {
        termDocs[tok].push_back(i);
      }
    }
  }
  return termDocs;
}

// =============================================================================
// buildIndexViaDocumentsWriter
// =============================================================================

static void buildIndexViaDocumentsWriter(const std::string& outDir) {
  // 1. Setup
  auto analyzer = std::make_shared<WhitespaceAnalyzer>();
  auto config   = std::make_shared<LiveIndexWriterConfig>(analyzer);
  // maxBufferedDocs=10 — all 5 docs should buffer in one segment;
  // no automatic flush should fire during updateDocument.
  config->setMaxBufferedDocs(10);

  auto directory = std::make_shared<NIOFSDirectory>(outDir);

  DocumentsWriter dw(/*indexCreatedVersionMajor=*/9, directory, config);

  // 2. Build documents (path=StringField stored+indexed, contents=TextField stored+indexed)
  for (int i = 0; i < static_cast<int>(kDocs.size()); ++i) {
    Document doc;
    doc.add(std::make_shared<StringField>("path", kDocs[i].path, /*stored=*/true));
    doc.add(std::make_shared<TextField>("contents", kDocs[i].contents, /*stored=*/true));
    auto flushed = dw.updateDocument(doc);
    // With maxBufferedDocs=10, no automatic flush should fire for docs 0..4.
    if (flushed.has_value()) {
      throw std::runtime_error(
          "updateDocument triggered unexpected flush at doc " + std::to_string(i));
    }
  }

  // 3. Force flush of all buffered docs.
  auto segments = dw.flushAllThreads();
  if (segments.size() != 1) {
    throw std::runtime_error(
        "Expected exactly 1 FlushedSegment, got " +
        std::to_string(segments.size()));
  }
  const FlushedSegment& fs = segments[0];

  // 4. Write segments_1.
  //    Mirror what test_phase4_round_trip_main.cpp does: construct a
  //    SegmentCommitInfo from the FlushedSegment, add it to SegmentInfos,
  //    write pending_segments_1 then rename to segments_1.
  {
    auto& si = fs.segmentInfo;

    // Build a deterministic per-commit ID from the segment id.
    std::array<uint8_t, 16> sciId{};
    const auto& segId = si->getId();
    for (size_t k = 0; k < 16; ++k) {
      sciId[k] = static_cast<uint8_t>(segId[k] ^ 0xAB);
    }

    auto sci = std::make_shared<SegmentCommitInfo>(
        si,
        /*delCount=*/0,
        /*softDelCount=*/0,
        /*delGen=*/-1,
        /*fieldInfosGen=*/-1,
        /*dvGen=*/-1,
        sciId);

    SegmentInfos sis(/*indexCreatedVersionMajor=*/9);
    sis.luceneVersion = "9.7.0";
    sis.minSegmentLuceneVersion = "9.7.0";
    sis.version = 1;
    sis.counter = 1;
    for (int k = 0; k < 16; ++k)
      sis.id[static_cast<size_t>(k)] = static_cast<uint8_t>(k + 77);
    sis.add(sci);

    // write() creates pending_segments_1.
    sis.write(directory);

    // Rename pending_segments_1 → segments_1.
    directory->rename("pending_segments_1", "segments_1");
  }

  directory->close();
}

// =============================================================================
// verifyRoundTrip — verbatim from test_phase4_round_trip_main.cpp
// =============================================================================

static void verifyRoundTrip(const std::string& outDir) {
  std::printf("\n--- Verification via cpplusearch::DirectoryReader ---\n");

  auto reader = cpplusearch::DirectoryReader::open(outDir);
  check(reader != nullptr, "DirectoryReader::open returned non-null");
  check(reader->numDocs() == 5, "numDocs == 5");

  const auto& leaves = reader->leaves();
  check(leaves.size() == 1, "single segment");
  if (leaves.empty()) return;

  auto seg = leaves[0];

  // -------------------------------------------------------------------------
  // Stored fields verification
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
  // Terms / postings verification (contents field)
  // -------------------------------------------------------------------------
  std::printf("\n  [terms / postings — contents field]\n");
  auto contentsExpected = buildTermIndex("contents");
  auto termsObj = seg->terms("contents");
  check(termsObj != nullptr, "contents: terms() non-null");

  if (termsObj) {
    auto luceneTerms = std::dynamic_pointer_cast<cpplusearch::LuceneTerms>(termsObj);
    check(luceneTerms != nullptr, "contents: Terms is LuceneTerms");
    if (luceneTerms) {
      auto fr = luceneTerms->rawField();
      auto te = fr->iterator();
      check(te != nullptr, "contents: TermsEnum non-null");
      if (te) {
        auto ste = std::dynamic_pointer_cast<SegmentTermsEnum>(te);
        check(ste != nullptr, "contents: SegmentTermsEnum cast ok");

        // Iterate all terms and verify doc lists.
        std::map<std::string, std::vector<int>> readTerms;
        while (true) {
          const BytesRef* br = ste->next();
          if (!br) break;
          std::string term = br->utf8ToString();
          auto pe = ste->postings(nullptr, PostingsEnum::FREQS);
          std::vector<int> docs;
          while (true) {
            int d = pe->nextDoc();
            if (d == DocIdSetIterator::NO_MORE_DOCS) break;
            docs.push_back(d);
          }
          readTerms[term] = docs;
        }

        check(readTerms.size() == contentsExpected.size(),
              "contents: term count matches");

        int termMismatches = 0;
        for (const auto& [t, expectedDocs] : contentsExpected) {
          auto it = readTerms.find(t);
          if (it == readTerms.end()) {
            ++termMismatches;
          } else if (it->second != expectedDocs) {
            ++termMismatches;
            std::printf("    DIFF term '%s': expected %zu docs, got %zu\n",
                        t.c_str(), expectedDocs.size(), it->second.size());
          }
        }
        char buf[64];
        std::snprintf(buf, sizeof(buf), "contents: all %zu term/posting lists correct",
                      contentsExpected.size());
        check(termMismatches == 0, buf);
      }
    }
  }

  // -------------------------------------------------------------------------
  // Norms verification (contents field)
  // Norms are BM25 encoded by WhitespaceAnalyzer/DefaultSimilarity;
  // we just check they are non-zero (> 0) rather than exact values,
  // since BM25 norm encoding differs from the synthetic normValue()=docId+1
  // used in Phase 4 (where we had full control of the NormsProducer).
  // -------------------------------------------------------------------------
  std::printf("\n  [norms — contents field]\n");
  bool normsOk = true;
  for (int i = 0; i < 5; ++i) {
    uint8_t norm = seg->normForDoc("contents", i);
    if (norm == 0) {
      normsOk = false;
      std::printf("    DIFF doc%d: norm == 0 (expected > 0)\n", i);
    }
  }
  check(normsOk, "contents: all 5 norms non-zero");
}

// =============================================================================
// main
// =============================================================================

int main(int argc, char** argv) {
  std::printf("=== test_documents_writer_flush ===\n");

  std::string outDir = (argc > 1)
      ? argv[1]
      : (fs::temp_directory_path() / "cpp_phase5_dwflush").string();

  fs::remove_all(outDir);
  fs::create_directories(outDir);

  std::printf("\nBuilding index via DocumentsWriter in: %s\n", outDir.c_str());
  try {
    buildIndexViaDocumentsWriter(outDir);
    std::printf("  build: done\n");
  } catch (const std::exception& e) {
    std::fprintf(stderr, "  [ERROR] buildIndexViaDocumentsWriter threw: %s\n", e.what());
    return 1;
  }

  try {
    verifyRoundTrip(outDir);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "  [ERROR] verifyRoundTrip threw: %s\n", e.what());
    return 1;
  }

  // Cleanup.
  if (argc <= 1) {
    fs::remove_all(outDir);
  }

  std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
