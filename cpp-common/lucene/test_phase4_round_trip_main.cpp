// Phase 4 Task 14 — test_phase4_round_trip_main.cpp
//
// Integration test: build a tiny index (5 docs / 2 fields) entirely via cpp
// Phase 4 writers, then open it with cpp Phase 2/3 readers and assert that
// every term, posting list, stored field, and norm value matches the input.
//
// Segment layout written:
//   _0.si          — Lucene90SegmentInfoFormat::write
//   _0.fnm         — Lucene94FieldInfosFormat::write
//   _0_Lucene90_0.tim/.tip/.tmd/.doc  — BlockTreeTermsWriter + PostingsWriter
//   _0_Lucene90_0.fdt/.fdx/.fdm       — Lucene90CompressingStoredFieldsWriter
//   _0_Lucene90_0.nvd/.nvm            — Lucene90NormsConsumer
//   segments_1                         — SegmentInfos::write + rename
//
// Read back via cpplusearch::DirectoryReader::open() (Phase 3).
//
// All parameters (chunkSize, codec name, suffix) are chosen to exactly match
// what cpplusearch::LuceneSegmentReader / Lucene95Codec expects.

// ---- cpp-common write-side includes ----------------------------------------
#include "codecs/blocktree/Lucene90BlockTreeTermsWriter.hpp"
#include "codecs/lucene90/Lucene90PostingsWriter.hpp"
#include "codecs/lucene90/Lucene90NormsConsumer.hpp"
#include "codecs/lucene90/Lucene90NormsFormat.hpp"
#include "codecs/lucene90/Lucene90SegmentInfoFormat.hpp"
#include "codecs/lucene94/Lucene94FieldInfosFormat.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.hpp"
#include "codecs/SegmentWriteState.hpp"
#include "index/SegmentInfos.hpp"
#include "index/SegmentCommitInfo.hpp"

// ---- cpp-common read-side includes ------------------------------------------
#include "codecs/blocktree/BlockTreeTermsReader.hpp"
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "codecs/lucene90/Lucene90PostingsReader.hpp"
#include "codecs/lucene90/Lucene90NormsProducer.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsReader.hpp"
#include "codecs/SegmentReadState.hpp"
#include "index/StoredFieldVisitor.hpp"

// ---- shared index types ------------------------------------------------------
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/SegmentInfo.hpp"
#include "index/IndexOptions.hpp"
#include "index/DocValuesType.hpp"
#include "index/Fields.hpp"
#include "index/Terms.hpp"
#include "index/TermsEnum.hpp"
#include "index/PostingsEnum.hpp"
#include "index/NumericDocValues.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"
#include "BytesRef.hpp"
#include "DocIdSetIterator.hpp"

// ---- cpplusearch DirectoryReader + LuceneTerms (Phase 3) -------------------
// Include from cpp-lusearch (added via include path in CMake).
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
#include <utility>

namespace fs = std::filesystem;
using namespace lucene;
using namespace lucene::codecs;
using namespace lucene::codecs::blocktree;
using namespace lucene::codecs::lucene90;
using namespace lucene::codecs::lucene90::compressing;
using namespace lucene::codecs::lucene94;
using namespace lucene::index;
using namespace lucene::store;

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
// Synthetic document dataset
// =============================================================================

// 5 documents, each with a "path" string field and a "contents" string field.
// "contents" is indexed (DOCS_AND_FREQS) and stored; "path" is indexed
// (DOCS_AND_FREQS) and stored.
// Norms are enabled on both indexed fields.

struct Doc {
  std::string path;
  std::string contents;
};

static const std::vector<Doc> kDocs = {
  { "/doc0/alpha",  "hello world lucene search" },
  { "/doc1/beta",   "hello foo bar lucene" },
  { "/doc2/gamma",  "search engine cpp port" },
  { "/doc3/delta",  "lucene search index segment" },
  { "/doc4/epsilon","world cpp index hello" },
};

// Build term → sorted list of doc IDs from kDocs[field].
static std::map<std::string, std::vector<int>>
buildTermIndex(const std::string& field) {
  std::map<std::string, std::vector<int>> termDocs;
  for (int i = 0; i < static_cast<int>(kDocs.size()); ++i) {
    const std::string& text = (field == "path") ? kDocs[i].path : kDocs[i].contents;
    // Tokenize: split on ' '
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
// Synthetic PostingsEnum — iterates a given list of doc IDs, freq=1 each
// =============================================================================

class ListPostingsEnum : public PostingsEnum {
 public:
  explicit ListPostingsEnum(std::vector<int> docs)
      : docs_(std::move(docs)), idx_(-1), docId_(-1) {}

  int nextDoc() override {
    ++idx_;
    if (idx_ >= static_cast<int>(docs_.size())) {
      docId_ = DocIdSetIterator::NO_MORE_DOCS;
      return docId_;
    }
    docId_ = docs_[idx_];
    return docId_;
  }
  int advance(int target) override {
    while (idx_ + 1 < static_cast<int>(docs_.size()) && docs_[idx_ + 1] < target) ++idx_;
    return nextDoc();
  }
  int64_t cost() const override { return static_cast<int64_t>(docs_.size()); }
  int docID() const override { return docId_; }
  int freq() const override { return 1; }
  int nextPosition() override { return -1; }
  int startOffset() const override { return -1; }
  int endOffset() const override { return -1; }
  const BytesRef* getPayload() const override { return nullptr; }

 private:
  std::vector<int> docs_;
  int idx_;
  int docId_;
};

// =============================================================================
// Synthetic TermsEnum — yields terms sorted alphabetically, each with a
// docFreq=|docList| and a ListPostingsEnum
// =============================================================================

class MapTermsEnum : public TermsEnum {
 public:
  explicit MapTermsEnum(const std::map<std::string, std::vector<int>>& termDocs)
      : it_(termDocs.cbegin()), end_(termDocs.cend()),
        termDocs_(termDocs), started_(false) {}

  const BytesRef* next() override {
    if (!started_) { started_ = true; it_ = termDocs_.cbegin(); }
    else ++it_;
    if (it_ == end_) return nullptr;
    current_ = BytesRef(it_->first);
    return &current_;
  }
  const BytesRef* term() const override {
    if (it_ == end_) return nullptr;
    return &current_;
  }
  int32_t docFreq() override {
    return static_cast<int32_t>(it_->second.size());
  }
  int64_t totalTermFreq() override {
    return static_cast<int64_t>(it_->second.size());
  }
  std::unique_ptr<PostingsEnum> postings(PostingsEnum* /*reuse*/, int /*flags*/) override {
    return std::make_unique<ListPostingsEnum>(it_->second);
  }

 private:
  std::map<std::string, std::vector<int>>::const_iterator it_, end_;
  const std::map<std::string, std::vector<int>>& termDocs_;
  bool started_;
  mutable BytesRef current_;
};

// =============================================================================
// Synthetic Terms
// =============================================================================

class MapTerms : public Terms {
 public:
  explicit MapTerms(std::map<std::string, std::vector<int>> termDocs)
      : termDocs_(std::move(termDocs)) {}

  std::shared_ptr<TermsEnum> iterator() override {
    return std::make_shared<MapTermsEnum>(termDocs_);
  }
  int64_t size() override { return static_cast<int64_t>(termDocs_.size()); }

 private:
  std::map<std::string, std::vector<int>> termDocs_;
};

// =============================================================================
// Synthetic Fields — yields "path" and "contents"
// =============================================================================

class SyntheticFields : public Fields {
 public:
  SyntheticFields() {
    pathTerms_ = buildTermIndex("path");
    contentsTerms_ = buildTermIndex("contents");
  }
  std::vector<std::string> names() const override {
    return { "contents", "path" };  // sorted alphabetically
  }
  std::shared_ptr<Terms> terms(const std::string& field) override {
    if (field == "path")     return std::make_shared<MapTerms>(pathTerms_);
    if (field == "contents") return std::make_shared<MapTerms>(contentsTerms_);
    return nullptr;
  }
  int size() const override { return 2; }

 private:
  std::map<std::string, std::vector<int>> pathTerms_;
  std::map<std::string, std::vector<int>> contentsTerms_;
};

// =============================================================================
// Synthetic NormsProducer — norm byte = (docID + 1) for both fields
// =============================================================================

class TestNumericDocValues : public NumericDocValues {
 public:
  explicit TestNumericDocValues(int numDocs, int64_t (*normFn)(int))
      : numDocs_(numDocs), normFn_(normFn), doc_(-1) {}
  int docID() const override { return doc_; }
  int nextDoc() override {
    ++doc_;
    if (doc_ >= numDocs_) { doc_ = DocIdSetIterator::NO_MORE_DOCS; }
    return doc_;
  }
  int advance(int target) override {
    doc_ = target;
    if (doc_ >= numDocs_) { doc_ = DocIdSetIterator::NO_MORE_DOCS; }
    return doc_;
  }
  bool advanceExact(int target) override {
    doc_ = target;
    return doc_ < numDocs_;
  }
  int64_t cost() const override { return static_cast<int64_t>(numDocs_); }
  int64_t longValue() override { return normFn_(doc_); }

 private:
  int numDocs_;
  int64_t (*normFn_)(int);
  int doc_;
};

static int64_t normValue(int docId) { return static_cast<int64_t>(docId + 1); }

class TestNormsProducer : public NormsProducer {
 public:
  explicit TestNormsProducer(int numDocs) : numDocs_(numDocs) {}
  std::shared_ptr<NumericDocValues> getNorms(const FieldInfo& /*fi*/) override {
    return std::make_shared<TestNumericDocValues>(numDocs_, normValue);
  }
  void checkIntegrity() override {}
  void close() override {}

 private:
  int numDocs_;
};

// =============================================================================
// CapturingStoredFieldVisitor — reusable in verification
// =============================================================================

struct CapturedField {
  std::string fieldName;
  std::string strVal;
};

class CapturingVisitor : public StoredFieldVisitor {
 public:
  std::vector<CapturedField> fields;
  Status needsField(const FieldInfo& fi) override { return Status::YES; }
  void stringField(const FieldInfo& fi, const std::string& v) override {
    fields.push_back({ fi.getName(), v });
  }
};

// =============================================================================
// Helpers
// =============================================================================

static std::array<uint8_t, 16> makeId(uint8_t seed) {
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(seed ^ i);
  return id;
}

static FieldInfo makeIndexedStoredField(const std::string& name, int number) {
  return FieldInfo(
      name, number,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,   // norms enabled
      /*storePayloads=*/false,
      IndexOptions::DOCS_AND_FREQS,
      DocValuesType::NONE,
      /*dvGen=*/-1, {},
      0, 0, 0, 0);
}

// =============================================================================
// buildTinyIndex — write all segment files into outDir
// =============================================================================

static void buildTinyIndex(const std::string& outDir) {
  const int kNumDocs = 5;
  const std::string kSegName = "_0";

  auto dir = std::make_shared<NIOFSDirectory>(outDir);
  IOContext ctx = IOContext::DEFAULT_CTX();

  // 1. SegmentInfo skeleton (no codec yet — we set it after writing .si).
  SegmentInfo::Version ver{9, 7, 0};
  auto segId = makeId(1);
  auto si = std::make_shared<SegmentInfo>(
      dir, ver, ver, kSegName, kNumDocs,
      /*isCompoundFile=*/false, /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});
  // Must initialize the file set before any component writer calls si->addFile().
  si->setFiles(std::set<std::string>{});

  // 2. FieldInfos: field 0="contents" (indexed+stored+norms),
  //               field 1="path"      (indexed+stored+norms).
  //    (fields must be ordered by field number)
  std::vector<FieldInfo> fiVec;
  fiVec.push_back(makeIndexedStoredField("contents", 0));
  fiVec.push_back(makeIndexedStoredField("path",     1));
  auto fieldInfos = std::make_shared<FieldInfos>(fiVec);

  // 3. Write _0.fnm  (Lucene94FieldInfosFormat)
  {
    Lucene94FieldInfosFormat fmt;
    fmt.write(*dir, *si, /*segmentSuffix=*/"", *fieldInfos, ctx);
  }

  // 4. Write _0_Lucene90_0.tim/.tip/.tmd/.doc  (BlockTreeTermsWriter + PostingsWriter)
  //    segmentSuffix must be "Lucene90_0" to match what Lucene95Codec expects.
  {
    SegmentWriteState wstate(dir, si, fieldInfos, ctx, "Lucene90_0");
    auto postingsWriter = std::make_shared<Lucene90PostingsWriter>(wstate);
    Lucene90BlockTreeTermsWriter termsWriter(
        wstate, postingsWriter,
        Lucene90BlockTreeTermsWriter::DEFAULT_MIN_BLOCK_SIZE,
        Lucene90BlockTreeTermsWriter::DEFAULT_MAX_BLOCK_SIZE);

    auto fields = std::make_shared<SyntheticFields>();
    termsWriter.write(fields, nullptr);
    termsWriter.close();
  }

  // 5. Write _0_Lucene90_0.fdt/.fdx/.fdm  (Lucene90CompressingStoredFieldsWriter)
  //    Must match exactly the params in Lucene95Codec::storedFieldsFormat():
  //      formatName="Lucene90StoredFieldsFastData", suffix="",
  //      BEST_SPEED, chunkSize=16384, maxDocsPerChunk=128, blockShift=10.
  {
    Lucene90CompressingStoredFieldsWriter sfWriter(
        *dir, *si, /*suffix=*/"", ctx,
        "Lucene90StoredFieldsFastData",
        CompressionMode::BEST_SPEED,
        /*chunkSize=*/16384,
        /*maxDocsPerChunk=*/128,
        /*blockShift=*/10);

    const FieldInfo& fiContents = *fieldInfos->fieldInfo("contents");
    const FieldInfo& fiPath     = *fieldInfos->fieldInfo("path");

    for (int i = 0; i < kNumDocs; ++i) {
      sfWriter.startDocument();
      sfWriter.writeField(fiContents, kDocs[i].contents);
      sfWriter.writeField(fiPath,     kDocs[i].path);
      sfWriter.finishDocument();
    }
    sfWriter.finish(*fieldInfos, kNumDocs);
    sfWriter.close();
  }

  // 6. Write _0.nvd/.nvm  (Lucene90NormsConsumer)
  //    LuceneSegmentReader opens norms with empty segmentSuffix, so we must
  //    write with empty suffix too (files: _0.nvd, _0.nvm).
  {
    SegmentWriteState wstate(dir, si, fieldInfos, ctx, "");
    Lucene90NormsConsumer normsWriter(
        wstate,
        Lucene90NormsFormat::DATA_CODEC,
        Lucene90NormsFormat::DATA_EXTENSION,
        Lucene90NormsFormat::METADATA_CODEC,
        Lucene90NormsFormat::METADATA_EXTENSION);

    auto normsProducer = std::make_shared<TestNormsProducer>(kNumDocs);
    normsWriter.addNormsField(*fieldInfos->fieldInfo("contents"), normsProducer);
    normsWriter.addNormsField(*fieldInfos->fieldInfo("path"),     normsProducer);
    normsWriter.close();
  }

  // 7. Write _0.si  (Lucene90SegmentInfoFormat)
  //    Must be written AFTER all component files so si->files() is populated.
  {
    Lucene90SegmentInfoFormat siFmt;
    siFmt.write(dir, *si, ctx);
  }

  // 8. Write segments_1  (SegmentInfos::write + rename pending→final)
  {
    // Build SegmentCommitInfo.
    std::array<uint8_t, 16> sciId = makeId(2);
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
    // 16-byte commit ID
    for (int i = 0; i < 16; ++i)
      sis.id[static_cast<size_t>(i)] = static_cast<uint8_t>(i + 99);
    sis.add(sci);

    // write() creates pending_segments_1 — rename to segments_1.
    sis.write(dir);

    // Rename pending_segments_1 → segments_1.
    dir->rename("pending_segments_1", "segments_1");
  }

  dir->close();
}

// =============================================================================
// verifyRoundTrip — open with cpp readers and assert values match
// =============================================================================

static void verifyRoundTrip(const std::string& outDir) {
  std::printf("\n--- Verification via cpplusearch::DirectoryReader ---\n");

  // Open via Phase 3 DirectoryReader.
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
    // Use the underlying BlockTreeTermsReader via rawField.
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
  // Norms verification (contents field — norm = docId+1)
  // -------------------------------------------------------------------------
  std::printf("\n  [norms — contents field]\n");
  bool normsOk = true;
  for (int i = 0; i < 5; ++i) {
    uint8_t norm = seg->normForDoc("contents", i);
    int64_t expected = normValue(i);
    if (norm != static_cast<uint8_t>(expected)) {
      normsOk = false;
      std::printf("    DIFF doc%d: expected norm %lld got %u\n",
                  i, static_cast<long long>(expected), static_cast<unsigned>(norm));
    }
  }
  check(normsOk, "contents: all 5 norms correct");
}

// =============================================================================
// main
// =============================================================================

int main(int argc, char** argv) {
  std::printf("=== test_phase4_round_trip ===\n");

  // Allow override of output dir (useful for external inspection).
  std::string outDir = (argc > 1)
      ? argv[1]
      : (fs::temp_directory_path() / "cpp_phase4_round_trip").string();

  // Create (or recreate) output directory.
  fs::remove_all(outDir);
  fs::create_directories(outDir);

  std::printf("\nBuilding tiny index in: %s\n", outDir.c_str());
  try {
    buildTinyIndex(outDir);
    std::printf("  build: done\n");
  } catch (const std::exception& e) {
    std::fprintf(stderr, "  [ERROR] buildTinyIndex threw: %s\n", e.what());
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
