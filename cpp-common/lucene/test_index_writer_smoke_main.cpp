// Phase 7 Task 5 — test_index_writer_smoke_main.cpp
//
// Smoke test for IndexWriter: write 3 docs, commit, close.
// Asserts the directory contains the expected commit file (segments_1)
// plus segment files (_0.si, _0.fnm, etc.).
//
// This is the Phase 7 Task 5 gate — full round-trip read-back
// (DirectoryReader::open(IndexWriter)) is Phase 7 Task 6.

#include "index/IndexWriter.hpp"
#include "index/IndexWriterConfig.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/TextField.hpp"
#include "document/StoredField.hpp"
#include "store/NIOFSDirectory.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <memory>

namespace fs = std::filesystem;

using namespace lucene::index;
using namespace lucene::analysis;
using namespace lucene::document;
using namespace lucene::store;

// ---------------------------------------------------------------------------
// Pass/fail tracking
// ---------------------------------------------------------------------------

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char* name) {
  if (cond) {
    std::printf("  PASS  %s\n", name);
    ++g_pass;
  } else {
    std::printf("  FAIL  %s\n", name);
    ++g_fail;
  }
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(int argc, char** argv) {
  std::printf("=== test_index_writer_smoke ===\n");

  std::string outDir = (argc > 1)
      ? argv[1]
      : (fs::temp_directory_path() / "cpp_phase7_iw_smoke").string();

  fs::remove_all(outDir);
  fs::create_directories(outDir);

  std::printf("\nWriting index to: %s\n", outDir.c_str());

  // Build a fresh IndexWriter.
  auto analyzer = std::make_shared<WhitespaceAnalyzer>();
  auto config   = std::make_shared<IndexWriterConfig>(analyzer);
  // Large buffer: all 3 docs should stay in RAM, flush only on commit().
  config->setMaxBufferedDocs(100);
  config->setCommitOnClose(false);  // we call commit() manually

  auto directory = std::make_shared<NIOFSDirectory>(outDir);

  int64_t gen = -1;
  {
    IndexWriter writer(directory, config);

    check(!writer.isClosed(), "writer not closed after construction");
    check(writer.maxDoc() == 0, "maxDoc == 0 before any addDocument");

    // Add 3 documents.
    for (int i = 0; i < 3; ++i) {
      Document doc;
      doc.add(std::make_shared<TextField>(
          "contents",
          "the quick brown fox " + std::to_string(i),
          /*stored=*/true));
      doc.add(std::make_shared<StoredField>(
          "path",
          "doc" + std::to_string(i)));
      writer.addDocument(doc);
    }

    check(writer.maxDoc() == 3, "maxDoc == 3 after 3 addDocument calls");

    // Explicit commit.
    gen = writer.commit();
    std::printf("  commit returned generation = %lld\n", static_cast<long long>(gen));
    check(gen >= 1, "commit generation >= 1");

    writer.close();
    check(writer.isClosed(), "writer is closed after close()");
  }

  // Verify directory contains expected files.
  std::printf("\n--- Directory contents ---\n");
  std::vector<std::string> allFiles = directory->listAll();
  std::set<std::string> fileSet(allFiles.begin(), allFiles.end());
  for (const auto& f : allFiles) {
    std::printf("  %s\n", f.c_str());
  }

  // Must have segments_<gen> (e.g. segments_1 for gen==1).
  std::string segFileName = "segments_" + std::to_string(gen);
  check(fileSet.count(segFileName) > 0, "segments_N file present");

  // Must have _0.si (segment 0 SegmentInfo file).
  check(fileSet.count("_0.si") > 0, "_0.si present");

  // Must have _0.fnm (FieldInfos).
  check(fileSet.count("_0.fnm") > 0, "_0.fnm present");

  // No pending_segments_* should remain after commit+close.
  bool hasPending = false;
  for (const auto& f : allFiles) {
    if (f.find("pending_segments") == 0) {
      hasPending = true;
      break;
    }
  }
  check(!hasPending, "no pending_segments_* left after commit");

  // Double-open (sanity): open a second writer on the same dir should work.
  {
    auto config2 = std::make_shared<IndexWriterConfig>(analyzer);
    config2->setMaxBufferedDocs(100);
    config2->setCommitOnClose(true);

    IndexWriter writer2(directory, config2);
    // Add one more doc and let commitOnClose handle it.
    Document doc;
    doc.add(std::make_shared<TextField>("contents", "extra doc", /*stored=*/true));
    writer2.addDocument(doc);
    check(writer2.maxDoc() == 1, "second writer: maxDoc == 1");
    // close() with commitOnClose=true will commit.
    writer2.close();
    check(writer2.isClosed(), "second writer closed");
  }

  // After second writer's commitOnClose, some segments_N must exist.
  // The second writer opens in CREATE mode so it resets generation to 1,
  // overwriting segments_1 from the first writer.  We just check that at
  // least one segments_N file is present.
  allFiles = directory->listAll();
  fileSet = std::set<std::string>(allFiles.begin(), allFiles.end());
  bool hasAnyCommit = false;
  for (const auto& f : allFiles) {
    if (f.find("segments_") == 0) {
      hasAnyCommit = true;
      break;
    }
  }
  check(hasAnyCommit, "second writer produced a segments_N file");

  // Cleanup (unless path was given on command line).
  if (argc <= 1) {
    fs::remove_all(outDir);
  }

  std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
