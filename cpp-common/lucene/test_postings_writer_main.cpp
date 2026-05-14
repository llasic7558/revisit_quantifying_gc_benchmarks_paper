// Phase 4 Task 6 — test_postings_writer_main.cpp
//
// Round-trip test: write postings with Lucene90PostingsWriter, read them back
// with Lucene90PostingsReader, and assert (docID, freq, positions) match.
//
// Tests:
//   1. singleton_no_positions — 1 doc, DOCS_ONLY (no freqs)
//   2. singleton_with_freq    — 1 doc, DOCS_AND_FREQS
//   3. multi_doc_no_positions — 5 docs, DOCS_AND_FREQS, no positions
//   4. multi_doc_with_positions — 4 docs, DOCS_AND_FREQS_AND_POSITIONS
//   5. large_block — 130 docs (> BLOCK_SIZE=128) with positions; exercises
//      block-encoded path AND the vInt tail.
//
// Infrastructure:
//   - NIOFSDirectory backed by a unique temp directory (filesystem round-trip).
//   - Minimal SegmentInfo / FieldInfos constructed manually.
//   - encodeTerm/decodeTerm exercised explicitly to match the terms-dict path.

#include "codecs/lucene90/Lucene90PostingsWriter.hpp"
#include "codecs/lucene90/Lucene90PostingsReader.hpp"
#include "codecs/lucene90/IntBlockTermState.hpp"
#include "codecs/lucene90/Lucene90PostingsFormat.hpp"
#include "codecs/SegmentWriteState.hpp"
#include "codecs/SegmentReadState.hpp"
#include "codecs/BlockTermState.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/SegmentInfo.hpp"
#include "index/IndexOptions.hpp"
#include "index/DocValuesType.hpp"
#include "index/PostingsEnum.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"
#include "store/IndexOutput.hpp"
#include "store/IndexInput.hpp"
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include "BytesRef.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

namespace fs = std::filesystem;
using namespace lucene::codecs::lucene90;
using namespace lucene::codecs;
using namespace lucene::index;
using namespace lucene::store;

// =============================================================================
// Helper: pass/fail counter
// =============================================================================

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

// =============================================================================
// In-memory DataOutput / DataInput for encodeTerm / decodeTerm
// =============================================================================

namespace {

class VecDataOut : public lucene::store::DataOutput {
 public:
  std::vector<uint8_t> buf;
  void writeByte(uint8_t b) override { buf.push_back(b); }
  void writeBytes(const uint8_t* src, size_t n) override {
    buf.insert(buf.end(), src, src + n);
  }
};

class VecDataIn : public lucene::store::DataInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos = 0;
  explicit VecDataIn(const std::vector<uint8_t>& s) : src(s) {}
  uint8_t readByte() override {
    if (pos >= src.size()) throw lucene::EOFException("VecDataIn EOF");
    return src[pos++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    if (pos + n > src.size()) throw lucene::EOFException("VecDataIn EOF");
    std::memcpy(dst, src.data() + pos, n);
    pos += n;
  }
  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<VecDataIn>(src);
    c->pos = pos;
    return c;
  }
};

}  // namespace

// =============================================================================
// Test fixture setup helpers
// =============================================================================

// Build a minimal SegmentInfo with a known 16-byte segment ID.
static std::shared_ptr<SegmentInfo> makeSegmentInfo(
    const std::string& segName,
    int maxDoc,
    const std::shared_ptr<lucene::store::Directory>& dir) {

  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(i + 1);

  SegmentInfo::Version v{9, 7, 0};
  return std::make_shared<SegmentInfo>(
      dir, v, v, segName, maxDoc, false,
      nullptr,  // codec (not needed here)
      std::map<std::string,std::string>{},
      id,
      std::map<std::string,std::string>{});
}

// Build a single FieldInfo.
static FieldInfo makeFieldInfo(const std::string& name, int num,
                                IndexOptions opts, bool storePayloads = false) {
  return FieldInfo(
      name, num,
      /*storeTermVector=*/false,
      /*omitNorms=*/true,
      storePayloads,
      opts,
      DocValuesType::NONE,
      /*dvGen=*/-1,
      {},
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0);
}

// Build FieldInfos from a list of FieldInfo.
static std::shared_ptr<FieldInfos> makeFieldInfos(
    std::vector<FieldInfo> fields) {
  return std::make_shared<FieldInfos>(std::move(fields));
}

// Create a fresh temp directory (cleaned up after each test).
static fs::path makeTempDir(const std::string& name) {
  auto p = fs::temp_directory_path() / ("test_postings_writer_" + name);
  fs::remove_all(p);
  fs::create_directories(p);
  return p;
}

// =============================================================================
// Round-trip helper
//
// Steps:
//   1. Construct Lucene90PostingsWriter, write .doc/.pos/.pay headers.
//   2. init() the writer with a VecDataOut terms stream.
//   3. setField() for the test field.
//   4. startTerm() / startDoc() / addPosition()* / finishDoc() per doc.
//   5. finishTerm() to populate the IntBlockTermState.
//   6. encodeTerm() into the VecDataOut.
//   7. close() the writer.
//   8. Construct Lucene90PostingsReader.
//   9. init() the reader from the VecDataOut bytes (VecDataIn).
//  10. decodeTerm() to reconstruct IntBlockTermState.
//  11. postings() → nextDoc() / freq() / nextPosition() per doc.
//
// =============================================================================

struct DocEntry {
  int docID;
  int freq;
  std::vector<int> positions;
};

// Write a list of DocEntry structs for a single term, then read them back.
// Returns true if round-trip matches.
static bool roundTrip(const fs::path& dir,
                      const std::string& segName,
                      const FieldInfo& fi,
                      const std::vector<DocEntry>& docs) {

  // Build field infos with just this one field.
  auto fieldInfos = makeFieldInfos({fi});
  int maxDoc = docs.back().docID + 1;
  auto niofs = std::make_shared<NIOFSDirectory>(dir.string());
  auto segInfo = makeSegmentInfo(segName, maxDoc, niofs);
  IOContext ctx;
  SegmentWriteState wstate(niofs, segInfo, fieldInfos, ctx);

  // ---- WRITE ----
  IntBlockTermState termState;
  {
    Lucene90PostingsWriter writer(wstate);

    // Write terms header to an in-memory buffer (simulates the terms dict file).
    VecDataOut termsOut;
    // init() calls writeIndexHeader + writeVInt(BLOCK_SIZE)
    // We need it as an IndexOutput because writeIndexHeader calls getFilePointer().
    // Use a simple wrapper that satisfies the interface.
    // Actually init() takes IndexOutput&. Let's write the header bytes another way:
    // We can write a small in-memory IndexOutput wrapper.
    // For simplicity, just create a real file.
    auto termsFile = niofs->createOutput(segName + ".tim", ctx);
    writer.init(*termsFile, wstate);
    // Save terms-stream pointer so we can read it back.
    int64_t termDataStart = termsFile->getFilePointer();

    writer.setField(fi);
    writer.startTerm(nullptr);

    for (const auto& doc : docs) {
      writer.startDoc(doc.docID, doc.freq);
      for (int pos : doc.positions) {
        writer.addPosition(pos, nullptr, -1, -1);
      }
      writer.finishDoc();
    }

    termState.docFreq = static_cast<int32_t>(docs.size());
    // Compute totalTermFreq.
    int64_t ttf = 0;
    for (const auto& doc : docs) ttf += doc.freq;
    // If DOCS_ONLY (no freqs), totalTermFreq == -1.
    if (fi.getIndexOptions() == IndexOptions::DOCS) {
      termState.totalTermFreq = -1;
    } else {
      termState.totalTermFreq = ttf;
    }
    writer.finishTerm(termState);

    // Encode term metadata into the terms file.
    writer.encodeTerm(*termsFile, fi, termState, /*absolute=*/true);
    int64_t termDataEnd = termsFile->getFilePointer();
    (void)termDataStart;
    (void)termDataEnd;

    termsFile->close();
    writer.close();
  }

  // ---- READ ----
  SegmentReadState rstate(niofs, segInfo, fieldInfos, ctx);

  Lucene90PostingsReader reader(rstate);

  // Read back the terms header.
  auto termsIn = niofs->openInput(segName + ".tim", ctx);
  reader.init(*termsIn, rstate);

  // Decode term state.
  auto readBack = std::make_unique<IntBlockTermState>();
  readBack->docFreq = termState.docFreq;
  readBack->totalTermFreq = termState.totalTermFreq;
  reader.decodeTerm(*termsIn, fi, *readBack, /*absolute=*/true);

  termsIn->close();

  // Pull a PostingsEnum with FREQS | POSITIONS flags.
  int enumFlags = PostingsEnum::NONE;
  if (fi.getIndexOptions() >= IndexOptions::DOCS_AND_FREQS) {
    enumFlags |= PostingsEnum::FREQS;
  }
  if (fi.getIndexOptions() >= IndexOptions::DOCS_AND_FREQS_AND_POSITIONS) {
    enumFlags |= PostingsEnum::POSITIONS;
  }

  auto pe = reader.postings(fi, *readBack, nullptr, enumFlags);

  bool ok = true;
  for (const auto& doc : docs) {
    int gotDoc = pe->nextDoc();
    if (gotDoc != doc.docID) {
      std::printf("    docID mismatch: expected %d got %d\n", doc.docID, gotDoc);
      ok = false;
    }
    if (enumFlags & PostingsEnum::FREQS) {
      int gotFreq = pe->freq();
      if (gotFreq != doc.freq) {
        std::printf("    freq mismatch for doc %d: expected %d got %d\n",
                    doc.docID, doc.freq, gotFreq);
        ok = false;
      }
    }
    if (enumFlags & PostingsEnum::POSITIONS) {
      for (int pos : doc.positions) {
        int gotPos = pe->nextPosition();
        if (gotPos != pos) {
          std::printf("    pos mismatch for doc %d: expected %d got %d\n",
                      doc.docID, pos, gotPos);
          ok = false;
        }
      }
    }
  }
  // Verify end of list.
  int gotEnd = pe->nextDoc();
  if (gotEnd != lucene::DocIdSetIterator::NO_MORE_DOCS) {
    std::printf("    expected NO_MORE_DOCS, got %d\n", gotEnd);
    ok = false;
  }

  reader.close();
  niofs->close();
  return ok;
}

// =============================================================================
// test 1: singleton, DOCS_ONLY
// =============================================================================
static void test_singleton_docs_only() {
  std::printf("\n[test_singleton_docs_only]\n");
  auto dir = makeTempDir("t1");
  FieldInfo fi = makeFieldInfo("f0", 0, IndexOptions::DOCS);
  std::vector<DocEntry> docs = {
    {/*docID=*/5, /*freq=*/1, /*positions=*/{}},
  };
  bool ok = roundTrip(dir, "_0", fi, docs);
  check(ok, "singleton_docs_only round-trip");
  fs::remove_all(dir);
}

// =============================================================================
// test 2: singleton, DOCS_AND_FREQS
// =============================================================================
static void test_singleton_with_freq() {
  std::printf("\n[test_singleton_with_freq]\n");
  auto dir = makeTempDir("t2");
  FieldInfo fi = makeFieldInfo("f0", 0, IndexOptions::DOCS_AND_FREQS);
  std::vector<DocEntry> docs = {
    {42, 3, {}},
  };
  bool ok = roundTrip(dir, "_0", fi, docs);
  check(ok, "singleton_with_freq round-trip");
  fs::remove_all(dir);
}

// =============================================================================
// test 3: multiple docs, DOCS_AND_FREQS (no positions)
// =============================================================================
static void test_multi_doc_no_positions() {
  std::printf("\n[test_multi_doc_no_positions]\n");
  auto dir = makeTempDir("t3");
  FieldInfo fi = makeFieldInfo("f0", 0, IndexOptions::DOCS_AND_FREQS);
  std::vector<DocEntry> docs = {
    {1, 2, {}},
    {5, 1, {}},
    {10, 4, {}},
    {20, 1, {}},
    {100, 7, {}},
  };
  bool ok = roundTrip(dir, "_0", fi, docs);
  check(ok, "multi_doc_no_positions round-trip");
  fs::remove_all(dir);
}

// =============================================================================
// test 4: multiple docs with positions
// =============================================================================
static void test_multi_doc_with_positions() {
  std::printf("\n[test_multi_doc_with_positions]\n");
  auto dir = makeTempDir("t4");
  FieldInfo fi = makeFieldInfo("f0", 0, IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);
  std::vector<DocEntry> docs = {
    {0,  2, {3,  8}},
    {3,  3, {0,  5,  12}},
    {7,  1, {6}},
    {15, 4, {1,  4,  9,  20}},
  };
  bool ok = roundTrip(dir, "_0", fi, docs);
  check(ok, "multi_doc_with_positions round-trip");
  fs::remove_all(dir);
}

// =============================================================================
// test 5: large block — 130 docs (crosses BLOCK_SIZE=128 boundary)
// =============================================================================
static void test_large_block() {
  std::printf("\n[test_large_block — 130 docs, crosses BLOCK_SIZE]\n");
  auto dir = makeTempDir("t5");
  FieldInfo fi = makeFieldInfo("f0", 0, IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);

  // Build 130 docs with small frequencies and monotonically increasing positions.
  std::vector<DocEntry> docs;
  docs.reserve(130);
  int cumPos = 0;
  for (int i = 0; i < 130; ++i) {
    int freq = (i % 3) + 1;  // 1, 2, or 3
    std::vector<int> positions;
    for (int j = 0; j < freq; ++j) {
      cumPos += (j == 0 ? i % 5 + 1 : 2);  // delta >= 1
      positions.push_back(cumPos);
    }
    docs.push_back({/*docID=*/i * 2, freq, std::move(positions)});
  }

  bool ok = roundTrip(dir, "_0", fi, docs);
  check(ok, "large_block (130 docs) round-trip");
  fs::remove_all(dir);
}

// =============================================================================
// main
// =============================================================================

int main() {
  std::printf("=== cpp_common_lucene_test_postings_writer ===\n");

  try {
    test_singleton_docs_only();
    test_singleton_with_freq();
    test_multi_doc_no_positions();
    test_multi_doc_with_positions();
    test_large_block();
  } catch (const std::exception& e) {
    std::printf("EXCEPTION: %s\n", e.what());
    ++g_fail;
  } catch (...) {
    std::printf("UNKNOWN EXCEPTION\n");
    ++g_fail;
  }

  std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
  return (g_fail == 0) ? 0 : 1;
}
