// Phase 5 Task 14 — test_indexing_chain_one_doc_main.cpp
//
// Integration test: drive one document through IndexingChain::processDocument
// with a WhitespaceAnalyzer and verify the resulting in-memory postings state.
//
// Document:
//   field "contents": "the quick brown fox jumps over the lazy dog"
//   field "path":     "doc1.txt"  (stored only, not indexed)
//
// Expected for "contents" (IndexOptions=DOCS_AND_FREQS_AND_POSITIONS):
//   tokens: the(0) quick(1) brown(2) fox(3) jumps(4) over(5) the(6) lazy(7) dog(8)
//   unique terms: 8  ("the" appears twice; all others once)
//   "the"  -> termFreq=2, last-position=6
//   others -> termFreq=1
//   positions written to prox stream:
//     "the": [0, 6]   (newTerm writes pos=0; addTerm writes delta=6)
//     each other term: [its ordinal position in the sentence]

#include "index/IndexingChain.hpp"
#include "index/FieldInfos.hpp"
#include "index/FieldInvertState.hpp"
#include "index/NormValuesWriter.hpp"
#include "index/SegmentInfo.hpp"
#include "index/LiveIndexWriterConfig.hpp"
#include "index/FreqProxTermsWriterPerField.hpp"
#include "index/FreqProxPostingsArray.hpp"
#include "index/TermsHashPerField.hpp"
#include "index/ByteSliceReader.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/TextField.hpp"
#include "document/StoredField.hpp"
#include "store/NIOFSDirectory.hpp"
#include "BytesRef.hpp"

#include <array>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

using namespace lucene;
using namespace lucene::index;
using namespace lucene::store;
using namespace lucene::document;
using namespace lucene::analysis;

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
// Helpers
// =============================================================================

static std::array<uint8_t, 16> makeId(uint8_t seed) {
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(seed ^ i);
  return id;
}

// Read all vints from a prox stream for a given termID.
// Returns the list of raw vint values (each = proxCode<<1 for no-payload).
static std::vector<int32_t> readProxStream(const TermsHashPerField& thpf,
                                            int32_t termID) {
  ByteSliceReader reader;
  thpf.initReader(reader, termID, /*stream=*/1);
  std::vector<int32_t> vals;
  // Read vints until eof
  // DataInput::readVInt reads one vint; we read until the slice reader is exhausted.
  // ByteSliceReader is a DataInput so readVInt() is inherited.
  while (!reader.eof()) {
    // readVInt from DataInput base
    int32_t b = static_cast<int32_t>(reader.readByte());
    int32_t val = b & 0x7f;
    if ((b & 0x80) != 0) {
      b = static_cast<int32_t>(reader.readByte());
      val |= (b & 0x7f) << 7;
      if ((b & 0x80) != 0) {
        b = static_cast<int32_t>(reader.readByte());
        val |= (b & 0x7f) << 14;
        if ((b & 0x80) != 0) {
          b = static_cast<int32_t>(reader.readByte());
          val |= (b & 0x7f) << 21;
          if ((b & 0x80) != 0) {
            b = static_cast<int32_t>(reader.readByte());
            val |= (b & 0x7f) << 28;
          }
        }
      }
    }
    vals.push_back(val);
  }
  return vals;
}

// =============================================================================
// main
// =============================================================================

int main() {
  std::printf("=== test_indexing_chain_one_doc ===\n\n");

  // -------------------------------------------------------------------------
  // 1. Create a temp directory for NIOFSDirectory (needed by StoredFieldsConsumer).
  // -------------------------------------------------------------------------
  std::string tmpDir = (fs::temp_directory_path() / "cpp_indexing_chain_one_doc").string();
  fs::remove_all(tmpDir);
  fs::create_directories(tmpDir);

  // -------------------------------------------------------------------------
  // 2. Build the infrastructure.
  // -------------------------------------------------------------------------
  auto analyzer = std::make_shared<WhitespaceAnalyzer>();
  auto config   = std::make_shared<LiveIndexWriterConfig>(analyzer);
  auto fieldInfosBuilder = std::make_shared<FieldInfos::Builder>();

  auto dir = std::make_shared<NIOFSDirectory>(tmpDir);

  SegmentInfo::Version ver{9, 7, 0};
  auto segId = makeId(42);
  auto segInfo = std::make_shared<SegmentInfo>(
      dir, ver, ver, "_0", /*maxDoc=*/1,
      /*isCompoundFile=*/false, /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});
  segInfo->setFiles(std::set<std::string>{});

  IndexingChain chain(/*indexCreatedVersionMajor=*/9,
                      segInfo, dir, fieldInfosBuilder, config);

  // -------------------------------------------------------------------------
  // 3. Build and process the document.
  // -------------------------------------------------------------------------
  Document doc;
  // TextField: indexed + tokenized + stored.
  // IndexOptions = DOCS_AND_FREQS_AND_POSITIONS (TextField default).
  doc.add(std::make_shared<TextField>(
      "contents", "the quick brown fox jumps over the lazy dog", /*stored=*/true));
  // StoredField: stored only (not indexed).
  doc.add(std::make_shared<StoredField>("path", std::string("doc1.txt")));

  try {
    chain.processDocument(0, doc);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "[ERROR] processDocument threw: %s\n", e.what());
    return 1;
  }

  std::printf("[stored + indexed fields processed successfully]\n\n");

  // -------------------------------------------------------------------------
  // 4. Retrieve the TermsHashPerField for "contents".
  // -------------------------------------------------------------------------
  auto thpf_base = chain.getTermsHashPerFieldForTesting("contents");
  check(thpf_base != nullptr, "getTermsHashPerFieldForTesting('contents') != nullptr");

  if (thpf_base == nullptr) {
    std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
    fs::remove_all(tmpDir);
    return g_fail == 0 ? 0 : 1;
  }

  // Cast to FreqProxTermsWriterPerField to access postings arrays.
  auto* fptf = dynamic_cast<FreqProxTermsWriterPerField*>(thpf_base.get());
  check(fptf != nullptr, "cast to FreqProxTermsWriterPerField succeeded");

  if (fptf == nullptr) {
    std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
    fs::remove_all(tmpDir);
    return g_fail == 0 ? 0 : 1;
  }

  // -------------------------------------------------------------------------
  // 5. Verify term count.
  //
  // Input: "the quick brown fox jumps over the lazy dog"
  // Tokens: the quick brown fox jumps over the lazy dog  (9 tokens)
  // Unique:  the quick brown fox jumps over lazy dog     (8 unique)
  // -------------------------------------------------------------------------
  const int kExpectedUniqueTerms = 8;
  int numTerms = thpf_base->getNumTerms();
  check(numTerms == kExpectedUniqueTerms, "unique term count == 8");

  // -------------------------------------------------------------------------
  // 6. Walk all terms and verify freqs and positions.
  // -------------------------------------------------------------------------
  std::printf("\n  [per-term verification]\n");

  // Build a map from term-text to termID by iterating termIDs 0..numTerms-1.
  // getTerm(termID) returns the BytesRef for that termID.
  std::map<std::string, int32_t> termIdByText;
  for (int32_t tid = 0; tid < numTerms; ++tid) {
    BytesRef br = thpf_base->getTerm(tid);
    std::string text = br.utf8ToString();
    termIdByText[text] = tid;
  }

  // Check we have all 8 unique terms.
  const std::vector<std::string> kExpectedTerms = {
      "brown", "dog", "fox", "jumps", "lazy", "over", "quick", "the"
  };
  for (const auto& t : kExpectedTerms) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "term '%s' is present", t.c_str());
    check(termIdByText.count(t) > 0, buf);
  }

  FreqProxPostingsArray* postings =
      dynamic_cast<FreqProxPostingsArray*>(fptf->postingsArray_.get());
  check(postings != nullptr, "postingsArray_ cast to FreqProxPostingsArray ok");

  if (postings == nullptr) {
    std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
    fs::remove_all(tmpDir);
    return g_fail == 0 ? 0 : 1;
  }

  // Verify "the" has freq=2 and last position 6.
  if (termIdByText.count("the")) {
    int32_t tid = termIdByText["the"];
    check(postings->termFreqs[tid] == 2, "\"the\" termFreq == 2");
    check(postings->lastPositions[tid] == 6, "\"the\" lastPosition == 6");
  }

  // Verify all other expected terms have freq=1.
  const std::vector<std::string> kSingleFreqTerms = {
      "quick", "brown", "fox", "jumps", "over", "lazy", "dog"
  };
  bool allSingleFreqOk = true;
  for (const auto& t : kSingleFreqTerms) {
    if (termIdByText.count(t)) {
      int32_t tid = termIdByText[t];
      if (postings->termFreqs[tid] != 1) {
        allSingleFreqOk = false;
        std::printf("    DIFF term '%s': expected freq=1, got %d\n",
                    t.c_str(), postings->termFreqs[tid]);
      }
    }
  }
  check(allSingleFreqOk, "all single-occurrence terms have termFreq == 1");

  // Verify expected positions for each single-freq term.
  // "the quick brown fox jumps over the lazy dog"
  //   pos:  0     1     2    3   4     5   6   7    8
  // Single-freq terms and their expected last positions:
  const std::map<std::string, int32_t> kExpectedLastPos = {
      {"quick", 1}, {"brown", 2}, {"fox", 3},
      {"jumps", 4}, {"over",  5}, {"lazy", 7}, {"dog", 8}
  };
  bool allPosOk = true;
  for (const auto& [term, expectedPos] : kExpectedLastPos) {
    if (termIdByText.count(term)) {
      int32_t tid = termIdByText[term];
      if (postings->lastPositions[tid] != expectedPos) {
        allPosOk = false;
        std::printf("    DIFF term '%s': expected lastPosition=%d, got %d\n",
                    term.c_str(), expectedPos, postings->lastPositions[tid]);
      }
    }
  }
  check(allPosOk, "all single-occurrence terms have correct lastPosition");

  // -------------------------------------------------------------------------
  // 7. Verify prox stream for "the" (appears at positions 0 and 6).
  //
  // newTerm writes: proxCode=0 -> vint(0<<1)=0
  // addTerm (same doc) writes: proxCode=6-0=6 -> vint(6<<1)=12
  //
  // The stream should contain two vint values: 0 and 12.
  // -------------------------------------------------------------------------
  std::printf("\n  [prox stream verification for 'the']\n");
  if (termIdByText.count("the")) {
    int32_t tid = termIdByText["the"];
    std::vector<int32_t> proxVals = readProxStream(*thpf_base, tid);
    // For a single-doc single-segment scenario, addTerm for same doc writes
    // the position delta to the stream (not flushed). The first position is
    // written in newTerm. The second occurrence (same doc) is written in addTerm.
    // So proxVals should be [0<<1=0, 6<<1=12] = [0, 12].
    check(proxVals.size() == 2, "prox stream for 'the' has 2 entries");
    if (proxVals.size() >= 2) {
      check(proxVals[0] == 0,  "prox[0] for 'the' == 0 (pos 0, no-payload bit)");
      check(proxVals[1] == 12, "prox[1] for 'the' == 12 (delta 6, no-payload bit)");
    }
  }

  // Verify prox stream for "fox" (appears at position 3, single occurrence).
  // newTerm writes: proxCode=3 -> vint(3<<1)=6
  std::printf("\n  [prox stream verification for 'fox']\n");
  if (termIdByText.count("fox")) {
    int32_t tid = termIdByText["fox"];
    std::vector<int32_t> proxVals = readProxStream(*thpf_base, tid);
    check(proxVals.size() == 1, "prox stream for 'fox' has 1 entry");
    if (!proxVals.empty()) {
      check(proxVals[0] == 6, "prox[0] for 'fox' == 6 (pos 3, no-payload bit -> 3<<1)");
    }
  }

  // -------------------------------------------------------------------------
  // 8. Verify "path" field is NOT indexed (stored only).
  // -------------------------------------------------------------------------
  std::printf("\n  [path field not indexed]\n");
  auto pathThpf = chain.getTermsHashPerFieldForTesting("path");
  check(pathThpf == nullptr, "getTermsHashPerFieldForTesting('path') == nullptr (stored-only)");

  // -------------------------------------------------------------------------
  // Cleanup
  // -------------------------------------------------------------------------
  fs::remove_all(tmpDir);

  std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
