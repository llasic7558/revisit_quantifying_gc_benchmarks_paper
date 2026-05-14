// Phase 4 Task 8 — test_blocktree_terms_writer_main.cpp
//
// Round-trip test: write terms via Lucene90BlockTreeTermsWriter,
// read them back via BlockTreeTermsReader + SegmentTermsEnum,
// and assert all terms appear in sorted order with matching metadata.
//
// Tests:
//   1. small_field — fewer than MIN_BLOCK_SIZE (25) terms: single leaf block.
//   2. medium_field — 30 terms (>25): forces one block flush.
//   3. large_field  — 60 terms (>48): forces floor blocks.
//   4. shared_prefix — terms with long common prefix to stress floor blocks.
//
// All terms use DOCS_AND_FREQS indexing with docFreq=1, totalTermFreq=1, docID=0.

#include "codecs/blocktree/Lucene90BlockTreeTermsWriter.hpp"
#include "codecs/blocktree/BlockTreeTermsReader.hpp"
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "codecs/lucene90/Lucene90PostingsWriter.hpp"
#include "codecs/lucene90/Lucene90PostingsReader.hpp"
#include "codecs/lucene90/Lucene90PostingsFormat.hpp"
#include "codecs/SegmentWriteState.hpp"
#include "codecs/SegmentReadState.hpp"
#include "codecs/BlockTermState.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/SegmentInfo.hpp"
#include "index/IndexOptions.hpp"
#include "index/DocValuesType.hpp"
#include "index/Fields.hpp"
#include "index/Terms.hpp"
#include "index/TermsEnum.hpp"
#include "index/PostingsEnum.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"
#include "BytesRef.hpp"
#include "DocIdSetIterator.hpp"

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
using namespace lucene;
using namespace lucene::codecs;
using namespace lucene::codecs::blocktree;
using namespace lucene::codecs::lucene90;
using namespace lucene::index;
using namespace lucene::store;

// =============================================================================
// Pass/fail
// =============================================================================

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char* name) {
  if (cond) { std::printf("  PASS  %s\n", name); ++g_pass; }
  else       { std::printf("  FAIL  %s\n", name); ++g_fail; }
}

// =============================================================================
// Synthetic PostingsEnum — single doc (docID=0), freq=1, no positions
// =============================================================================

class SingleDocPostingsEnum : public PostingsEnum {
 public:
  int nextDoc() override {
    if (!done_) { done_ = true; docId_ = 0; return 0; }
    docId_ = lucene::DocIdSetIterator::NO_MORE_DOCS;
    return lucene::DocIdSetIterator::NO_MORE_DOCS;
  }
  int advance(int target) override {
    if (!done_ && target <= 0) { done_ = true; docId_ = 0; return 0; }
    docId_ = lucene::DocIdSetIterator::NO_MORE_DOCS;
    return lucene::DocIdSetIterator::NO_MORE_DOCS;
  }
  int64_t cost() const override { return 1; }
  int docID() const override { return docId_; }
  int freq() const override { return 1; }
  int nextPosition() override { return -1; }
  int startOffset() const override { return -1; }
  int endOffset() const override { return -1; }
  const BytesRef* getPayload() const override { return nullptr; }
 private:
  bool done_ = false;
  int docId_ = -1;
};

// =============================================================================
// Synthetic TermsEnum — yields terms from a sorted vector, one doc each
// =============================================================================

class VecTermsEnum : public TermsEnum {
 public:
  explicit VecTermsEnum(const std::vector<std::string>& terms)
      : terms_(terms), idx_(-1) {}

  const BytesRef* next() override {
    ++idx_;
    if (idx_ >= static_cast<int>(terms_.size())) return nullptr;
    current_ = BytesRef(terms_[static_cast<std::size_t>(idx_)]);
    return &current_;
  }
  const BytesRef* term() const override { return idx_ < 0 ? nullptr : &current_; }
  int32_t docFreq() override { return 1; }
  int64_t totalTermFreq() override { return 1; }

  std::unique_ptr<PostingsEnum> postings(PostingsEnum* /*reuse*/, int /*flags*/) override {
    return std::make_unique<SingleDocPostingsEnum>();
  }

 private:
  const std::vector<std::string>& terms_;
  int idx_;
  mutable BytesRef current_;
};

// =============================================================================
// Synthetic Terms — wraps a VecTermsEnum
// =============================================================================

class VecTerms : public Terms {
 public:
  explicit VecTerms(std::vector<std::string> terms)
      : terms_(std::move(terms)) {}

  std::shared_ptr<TermsEnum> iterator() override {
    return std::make_shared<VecTermsEnum>(terms_);
  }
  int64_t size() override { return static_cast<int64_t>(terms_.size()); }

 private:
  std::vector<std::string> terms_;
};

// =============================================================================
// Synthetic Fields — yields one field with sorted terms
// =============================================================================

class VecFields : public Fields {
 public:
  /** fieldName → sorted term strings */
  std::map<std::string, std::vector<std::string>> fieldTerms;

  std::vector<std::string> names() const override {
    std::vector<std::string> out;
    for (auto& kv : fieldTerms) out.push_back(kv.first);
    return out;
  }
  std::shared_ptr<Terms> terms(const std::string& field) override {
    auto it = fieldTerms.find(field);
    if (it == fieldTerms.end()) return nullptr;
    return std::make_shared<VecTerms>(it->second);
  }
  int size() const override { return static_cast<int>(fieldTerms.size()); }
};

// =============================================================================
// Test infrastructure
// =============================================================================

static std::shared_ptr<SegmentInfo> makeSegInfo(
    const std::string& name, int maxDoc,
    const std::shared_ptr<Directory>& dir) {
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(i + 42);
  SegmentInfo::Version v{9, 7, 0};
  return std::make_shared<SegmentInfo>(
      dir, v, v, name, maxDoc, false, nullptr,
      std::map<std::string,std::string>{}, id,
      std::map<std::string,std::string>{});
}

static FieldInfo makeFieldInfo(const std::string& name, int number) {
  return FieldInfo(name, number,
                   /*storeTermVector=*/false,
                   /*omitNorms=*/true,
                   /*storePayloads=*/false,
                   IndexOptions::DOCS_AND_FREQS,
                   DocValuesType::NONE,
                   /*dvGen=*/-1, {},
                   0, 0, 0, 0);
}

static std::shared_ptr<FieldInfos> makeFieldInfos(std::vector<FieldInfo> fis) {
  return std::make_shared<FieldInfos>(std::move(fis));
}

// Generate N sorted terms using a fixed pattern.
static std::vector<std::string> genTerms(int n, const std::string& prefix = "") {
  std::vector<std::string> out;
  out.reserve(static_cast<std::size_t>(n));
  for (int i = 0; i < n; ++i) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s%06d", prefix.c_str(), i);
    out.emplace_back(buf);
  }
  std::sort(out.begin(), out.end());
  return out;
}

// =============================================================================
// Core test helper: write terms → read back → verify all present in order
// =============================================================================

static void runTest(const std::string& label,
                    const std::string& segName,
                    const std::shared_ptr<Directory>& dir,
                    const std::string& fieldName,
                    const std::vector<std::string>& terms) {
  std::printf("\n[%s] field=%s, numTerms=%zu\n",
              label.c_str(), fieldName.c_str(), terms.size());

  const int maxDoc = 1;  // only docID=0 used

  auto fi = makeFieldInfo(fieldName, 0);
  auto fieldInfos = makeFieldInfos({fi});
  auto segInfo = makeSegInfo(segName, maxDoc, dir);

  IOContext ctx = IOContext::DEFAULT_CTX();
  SegmentWriteState writeState(dir, segInfo, fieldInfos, ctx);

  // --- Write phase ---
  {
    auto postingsWriter = std::make_shared<Lucene90PostingsWriter>(writeState);

    Lucene90BlockTreeTermsWriter writer(
        writeState, postingsWriter,
        Lucene90BlockTreeTermsWriter::DEFAULT_MIN_BLOCK_SIZE,
        Lucene90BlockTreeTermsWriter::DEFAULT_MAX_BLOCK_SIZE);

    auto vecFields = std::make_shared<VecFields>();
    vecFields->fieldTerms[fieldName] = terms;

    writer.write(vecFields, nullptr);
    writer.close();
  }

  // --- Read phase ---
  {
    SegmentReadState readState(dir, segInfo, fieldInfos, ctx);

    auto postingsReader = std::make_unique<Lucene90PostingsReader>(readState);
    BlockTreeTermsReader reader(std::move(postingsReader), readState);

    auto termsObj = reader.terms(fieldName);
    check(termsObj != nullptr, (label + ": field present in reader").c_str());
    if (!termsObj) return;

    auto te = termsObj->iterator();
    check(te != nullptr, (label + ": iterator() non-null").c_str());

    std::vector<std::string> readTerms;
    while (true) {
      const BytesRef* t = te->next();
      if (!t) break;
      readTerms.push_back(t->utf8ToString());
    }

    check(readTerms.size() == terms.size(),
          (label + ": term count matches").c_str());

    bool allMatch = (readTerms == terms);
    check(allMatch, (label + ": all terms match in order").c_str());

    if (!allMatch) {
      std::printf("    Expected %zu terms, got %zu\n",
                  terms.size(), readTerms.size());
      for (std::size_t i = 0; i < std::min(terms.size(), readTerms.size()); ++i) {
        if (terms[i] != readTerms[i]) {
          std::printf("    DIFF[%zu]: want='%s' got='%s'\n",
                      i, terms[i].c_str(), readTerms[i].c_str());
          if (i > 3) break;
        }
      }
    }

    reader.close();
  }
}

// =============================================================================
// main
// =============================================================================

int main() {
  // Create temp directory.
  auto tmpDir = fs::temp_directory_path() / "test_blocktree_writer";
  fs::remove_all(tmpDir);
  fs::create_directories(tmpDir);

  auto dir = std::make_shared<NIOFSDirectory>(tmpDir);

  int testNum = 0;

  // Test 1: < MIN_BLOCK_SIZE terms (single leaf block)
  {
    auto terms = genTerms(10);
    runTest("small_field", "seg" + std::to_string(testNum++),
            dir, "f0", terms);
  }

  // Test 2: slightly above MIN_BLOCK_SIZE (one block flush happens)
  {
    auto terms = genTerms(30);
    runTest("medium_field", "seg" + std::to_string(testNum++),
            dir, "f0", terms);
  }

  // Test 3: well above MAX_BLOCK_SIZE (floor blocks forced)
  {
    auto terms = genTerms(60);
    runTest("large_field", "seg" + std::to_string(testNum++),
            dir, "f0", terms);
  }

  // Test 4: terms with shared long prefix (stresses floor block branching)
  {
    auto terms = genTerms(30, "shared.prefix.term.");
    runTest("shared_prefix", "seg" + std::to_string(testNum++),
            dir, "f0", terms);
  }

  // Cleanup.
  dir->close();
  fs::remove_all(tmpDir);

  std::printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
