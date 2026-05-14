# cpp-lusearch Phase 3 — Lucene-Native Retrofit Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Retrofit `cpp-lusearch/` so it reads Java-produced Lucene 9.7.0 indexes via the cpp-common Phase 2 codec stack instead of `SimplifiedInvIndex`. After this phase, cpp-lusearch search produces TopDocs equivalent to Java DaCapo lusearch on the same Java-built index.

**Architecture:** Add `DirectoryReader` (entry point) + `LuceneSegmentReader` (concrete `LeafReader` backed by `BlockTreeTermsReader`/`Lucene90PostingsReader`/`Lucene90NormsProducer`/`Lucene90CompressingStoredFieldsReader`). The existing `SimplifiedInvIndex` path stays behind a `CPP_LUSEARCH_LEGACY_FORMAT` build flag until the four-way gate passes; then it is deleted. Adapter classes bridge cpp-common's wider `PostingsEnum`/`Terms`/`TermsEnum` to cpp-lusearch's narrower abstractions.

**Tech Stack:** C++17, CMake 3.16+, Phase 2 static libs (`cpp_common_lucene_blocktree_terms_reader`, `_lucene90_postings_reader`, `_lucene90_norms`, `_compressing_stored_fields`, `_lucene95_codec`, `_segment_infos`), pytest harness, Java 25 (Corretto) for fixture generation + reference Lucene runs.

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` (§6.3 Phase 3, §7.3 four-way gate)
- Phase 2 exit: `cpp-common/lucene/PHASE2_EXIT.md`
- Existing simplified-format spec (to be retired): `cpp-lusearch/INDEX_FORMAT.md`
- Phase 2 fixtures (already committed): `cpp-common/lucene/test_fixtures/{tiny_index,multi_segment}` + `.expected.txt`

**Fidelity rules (carried over from Phase 1/2):**
1. Java class graph mirrored: `class X` → C++ `class X` held via `shared_ptr`. Virtual dispatch on abstracts.
2. Each new class in its own `.hpp/.cpp` pair under the appropriate subdir.
3. Per-class STATIC library convention: `cpp_lusearch_<snake_case>` for cpp-lusearch targets; existing `cpp_common_lucene_<snake>` for shared.
4. `int64_t` everywhere Java uses `long`. Never C++ `long`.
5. `lucene::IOException` / `CorruptIndexException` etc. propagate as `std::runtime_error` subclasses (or the dedicated classes already in `cpp-lusearch/`).
6. Forward decl over full include in headers.
7. Ignore clangd C++17-extensions / unused-includes / std::optional / std::filesystem warnings (LSP artifact; build is C++17).
8. Wrap narrowing literals with `static_cast<int32_t>(...)` if `-Wnarrowing` fires.

---

## File structure after this plan

**Created in `cpp-lusearch/`:**
- `DirectoryReader.{hpp,cpp}` — entry point: opens a directory, reads `segments_N`, constructs per-segment `LuceneSegmentReader`s.
- `LuceneSegmentReader.{hpp,cpp}` — concrete `LeafReader` backed by Phase 2 readers.
- `LuceneTerms.{hpp,cpp}` — `Terms` impl wrapping a `lucene::codecs::blocktree::FieldReader`.
- `LucenePostingsEnum.{hpp,cpp}` — adapter from `lucene::index::PostingsEnum` (cpp-common) to `cpplusearch::PostingsEnum` (cpp-lusearch).
- `LuceneStoredFields.{hpp,cpp}` — wraps `Lucene90CompressingStoredFieldsReader::visitDocument` to extract a single field's value as `std::string`.
- `test_directory_reader_main.cpp`, `test_lucene_segment_reader_main.cpp` — new unit tests.

**Modified in `cpp-lusearch/`:**
- `SegmentReader.{hpp,cpp}` — extended to optionally back its abstract `LeafReader` API onto a `LuceneSegmentReader` (legacy `SimplifiedInvIndex` path kept behind `#ifdef CPP_LUSEARCH_LEGACY_FORMAT`).
- `IndexReader.{hpp,cpp}` — extended with `storedField(int docId, const std::string& field)` returning `std::optional<std::string>`. New abstract method.
- `IndexSearcher.cpp` — multi-segment iteration via `DirectoryReader::leaves()` (currently single-`SegmentReader`).
- `Terms.{hpp,cpp}` / `PostingsEnum.{hpp,cpp}` — `SimplifiedInvIndex*` concretes wrapped in `#ifdef`.
- `main.cpp` — opens via `DirectoryReader::open(dir)` instead of `SimplifiedInvIndex::load(dir)`.
- `CMakeLists.txt` — links the cpp-common Phase 2 libs; per-class STATIC library targets for the new files.
- `test_lusearch_equivalence.py` — points at Java-built fixtures; runs four-way gate.

**Created in `docs/superpowers/specs/`:**
- (Reuses existing `2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md`.)

**Test fixtures:**
- `cpp-common/lucene/test_fixtures/tiny_index/` (already committed Phase 2)
- `cpp-common/lucene/test_fixtures/multi_segment/` (already committed Phase 2)
- `cpp-lusearch/test_fixtures/dacapo_small/` (NEW — DaCapo small lusearch corpus indexed by `dacapo-luindex.jar`)
- `cpp-lusearch/test_fixtures/dacapo_small.queries.txt` (queries from DaCapo small)
- `cpp-lusearch/test_fixtures/dacapo_small.java.expected.tsv` (Java lusearch reference TopDocs output)

---

## Exit criterion (per design spec §7.3)

Phase 3 is done when all four hold:

1. **All Phase 1+2 unit tests still pass** — `make test-cpp-lucene` (12/12) + `make test-cpp-lucene-phase2` (21/21 unit + 2/2 fixture walks).
2. **All cpp-lusearch unit tests pass** — `make test-cpp-lusearch` covers the new `LuceneSegmentReader`, `DirectoryReader`, `LuceneTerms`, `LucenePostingsEnum` plus the existing test surface (rewired to the new readers).
3. **Java-side gate** — `cpp-lusearch` opens `cpp-common/lucene/test_fixtures/tiny_index` and `multi_segment` (Java-built) and produces the same per-term postings + scores as a Java `IndexSearcher` reference run on the same index. A pytest in `cpp-lusearch/test_lusearch_equivalence.py` automates this.
4. **DaCapo `small` workload gate** — `cpp-lusearch` opens a DaCapo-luindex-built index and produces TopDocs equivalent to `dacapo-luindex.jar lusearch -s small` on the same index. Equivalence rules per design spec §7.3 (canonical doc identifier match, top-K=10 overlap, BM25 score within 1e-6, ties resolved by score-then-docID).

---

## Task 1: CMake — link cpp-lusearch against cpp-common Phase 2 libs

**Files:**
- Modify: `cpp-lusearch/CMakeLists.txt`

The cpp-lusearch CMakeLists currently builds standalone targets that depend only on cpp-common Phase 1 / α / β / γ pieces. Phase 3 needs the read-side codec (`blocktree_terms_reader`, `lucene90_postings_reader`, `lucene90_norms`, `compressing_stored_fields`, `lucene95_codec`, `segment_infos`, `lucene90_segment_info_format`, `lucene90_field_infos_format`).

- [ ] **Step 1: Inspect existing CMakeLists**

```bash
grep -n "target_link_libraries\|cpp_common_lucene" cpp-lusearch/CMakeLists.txt | head -50
```

Identify the central cpp-lusearch lib (likely `cpp_lusearch_segment_reader` or similar) that needs the Phase 2 deps.

- [ ] **Step 2: Add Phase 2 link deps**

For each cpp-lusearch target that will use the new readers (`SegmentReader`, future `DirectoryReader`, future `LuceneSegmentReader`, future `LuceneTerms`, future `LucenePostingsEnum`), append:

```cmake
target_link_libraries(<existing_target> PUBLIC
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_segment_infos
    cpp_common_lucene_lucene90_segment_info_format
    cpp_common_lucene_lucene90_field_infos_format
    cpp_common_lucene_lucene90_compound_format
    cpp_common_lucene_fs_directory)
```

- [ ] **Step 3: Build to verify nothing regresses**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 2>&1 | tail -10
ctest -R '^cpp_(common_lucene|lusearch)_' --output-on-failure 2>&1 | tail -5
```

Expected: clean build, all existing tests pass.

- [ ] **Step 4: Commit**

```bash
git add cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: link against cpp-common Phase 2 codec libs (Phase 3 Task 1)"
```

---

## Task 2: Extend `IndexReader` with multi-field stored field accessor

**Files:**
- Modify: `cpp-lusearch/IndexReader.hpp` (add abstract `storedField`)
- Modify: `cpp-lusearch/IndexReader.cpp` (no change — abstract)

The four-way gate compares `path` field values across runs. The existing `IndexReader` exposes only `numDocs/maxDoc/docFreq/totalTermFreq` — no stored-field access.

- [ ] **Step 1: Add the abstract method to `IndexReader.hpp`**

```cpp
#include <optional>   // add at top

// In class IndexReader:
virtual std::optional<std::string> storedField(int docId, const std::string& field) const = 0;
```

- [ ] **Step 2: Build to confirm the abstract addition cascades to `SegmentReader`**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
make -j4 2>&1 | tail -10
```

Expected: failure — `SegmentReader` doesn't override `storedField`. Confirms the abstract is reachable.

- [ ] **Step 3: Add a stub override in `SegmentReader.hpp`**

```cpp
std::optional<std::string> storedField(int docId, const std::string& field) const override;
```

And in `SegmentReader.cpp`:

```cpp
std::optional<std::string> SegmentReader::storedField(int docId, const std::string& field) const {
    (void)docId; (void)field;
    return std::nullopt;  // SimplifiedInvIndex has no stored fields. Real impl in Task 7.
}
```

- [ ] **Step 4: Rebuild + run existing tests**

```bash
make -j4 && ctest -R '^cpp_lusearch_' --output-on-failure 2>&1 | tail -5
```

Expected: clean.

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/IndexReader.hpp cpp-lusearch/SegmentReader.hpp cpp-lusearch/SegmentReader.cpp
git commit -m "cpp-lusearch: add IndexReader::storedField abstract (Phase 3 Task 2)"
```

---

## Task 3: `LucenePostingsEnum` — adapter from cpp-common to cpp-lusearch

**Files:**
- Create: `cpp-lusearch/LucenePostingsEnum.{hpp,cpp}`
- Create: `cpp-lusearch/test_lucene_postings_enum_main.cpp`

cpp-common's `lucene::index::PostingsEnum` (Phase 2 Task 15) returns `std::unique_ptr<PostingsEnum>` with `nextDoc()` / `docID()` / `freq()` / `cost()`. cpp-lusearch's narrower `cpplusearch::PostingsEnum` exposes the same surface but is a different class. Adapter wraps the cpp-common one.

- [ ] **Step 1: Write failing test** `cpp-lusearch/test_lucene_postings_enum_main.cpp`

```cpp
#include "LucenePostingsEnum.hpp"
#include <cassert>
#include <cstdio>

// Simple mock cpp-common PostingsEnum that yields a fixed sequence.
namespace {
class MockInnerEnum : public lucene::index::PostingsEnum {
 public:
  std::vector<std::pair<int, int>> docFreqs;  // (docID, freq)
  size_t cur_ = std::numeric_limits<size_t>::max();
  int docID() const override {
    if (cur_ == std::numeric_limits<size_t>::max()) return -1;
    if (cur_ >= docFreqs.size()) return NO_MORE_DOCS;
    return docFreqs[cur_].first;
  }
  int nextDoc() override {
    cur_ = (cur_ == std::numeric_limits<size_t>::max()) ? 0 : cur_ + 1;
    return docID();
  }
  int advance(int target) override {
    while (nextDoc() < target && docID() != NO_MORE_DOCS) {}
    return docID();
  }
  int freq() const override { return docFreqs[cur_].second; }
  int64_t cost() const override { return static_cast<int64_t>(docFreqs.size()); }
  int nextPosition() override { return -1; }
  int startOffset() const override { return -1; }
  int endOffset() const override { return -1; }
  std::shared_ptr<lucene::BytesRef> getPayload() override { return nullptr; }
};
}

int main() {
  auto inner = std::make_unique<MockInnerEnum>();
  inner->docFreqs = {{1, 3}, {5, 2}, {7, 1}};
  cpplusearch::LucenePostingsEnum adapter(std::move(inner));

  assert(adapter.docId() == -1);

  assert(adapter.nextDoc() == 1);
  assert(adapter.docId() == 1);
  assert(adapter.freq() == 3);

  assert(adapter.nextDoc() == 5);
  assert(adapter.freq() == 2);

  assert(adapter.nextDoc() == 7);
  assert(adapter.freq() == 1);

  assert(adapter.nextDoc() == cpplusearch::PostingsEnum::NO_MORE_DOCS);

  assert(adapter.cost() == 3);

  std::printf("test_lucene_postings_enum_main: 5 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `LucenePostingsEnum.hpp`**

```cpp
#ifndef CPP_LUSEARCH_LUCENE_POSTINGS_ENUM_HPP
#define CPP_LUSEARCH_LUCENE_POSTINGS_ENUM_HPP

#include "PostingsEnum.hpp"
#include "index/PostingsEnum.hpp"   // cpp-common abstract
#include <memory>

namespace cpplusearch {

// Adapter: wraps a cpp-common lucene::index::PostingsEnum (returned by
// Lucene90PostingsReader/BlockTreeTermsReader) as a cpplusearch::PostingsEnum.
class LucenePostingsEnum : public PostingsEnum {
 public:
  explicit LucenePostingsEnum(std::unique_ptr<lucene::index::PostingsEnum> inner);

  int     docId()   const override;
  int     nextDoc() override;
  int     freq()    const override;
  int64_t cost()    const override;

 private:
  std::unique_ptr<lucene::index::PostingsEnum> inner_;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 3: Write `LucenePostingsEnum.cpp`**

```cpp
#include "LucenePostingsEnum.hpp"

namespace cpplusearch {

LucenePostingsEnum::LucenePostingsEnum(std::unique_ptr<lucene::index::PostingsEnum> inner)
    : inner_(std::move(inner)) {}

int LucenePostingsEnum::docId() const {
  int d = inner_->docID();
  // cpp-common uses Integer.MAX_VALUE as NO_MORE_DOCS, same as cpp-lusearch.
  return d;
}

int LucenePostingsEnum::nextDoc() {
  return inner_->nextDoc();
}

int LucenePostingsEnum::freq() const {
  return inner_->freq();
}

int64_t LucenePostingsEnum::cost() const {
  return inner_->cost();
}

}  // namespace cpplusearch
```

- [ ] **Step 4: Append to `cpp-lusearch/CMakeLists.txt`**

```cmake
add_library(cpp_lusearch_lucene_postings_enum STATIC LucenePostingsEnum.cpp)
target_include_directories(cpp_lusearch_lucene_postings_enum PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_postings_enum PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_postings_enum PUBLIC
    cpp_lusearch_postings_enum
    cpp_common_lucene_lucene90_postings_reader)

add_executable(cpp_lusearch_test_lucene_postings_enum test_lucene_postings_enum_main.cpp)
target_link_libraries(cpp_lusearch_test_lucene_postings_enum PRIVATE
    cpp_lusearch_lucene_postings_enum)
add_test(NAME cpp_lusearch_lucene_postings_enum
         COMMAND cpp_lusearch_test_lucene_postings_enum)
set_tests_properties(cpp_lusearch_lucene_postings_enum PROPERTIES LABELS "unit")
```

If `cpp_lusearch_postings_enum` library doesn't exist (PostingsEnum may be a header-only or inline class), substitute the actual lib that defines `cpplusearch::PostingsEnum`. Check via:

```bash
grep -n "add_library.*postings_enum\|cpplusearch::PostingsEnum" cpp-lusearch/CMakeLists.txt cpp-lusearch/PostingsEnum.cpp
```

- [ ] **Step 5: Build + run**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 cpp_lusearch_test_lucene_postings_enum 2>&1 | tail -10
ctest -R '^cpp_lusearch_lucene_postings_enum$' --output-on-failure
```

Expected: `test_lucene_postings_enum_main: 5 tests passed`.

- [ ] **Step 6: Commit**

```bash
git add cpp-lusearch/LucenePostingsEnum.hpp cpp-lusearch/LucenePostingsEnum.cpp \
        cpp-lusearch/test_lucene_postings_enum_main.cpp \
        cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: LucenePostingsEnum adapter (Phase 3 Task 3)"
```

---

## Task 4: `LuceneTerms` — `Terms` impl wrapping a `FieldReader`

**Files:**
- Create: `cpp-lusearch/LuceneTerms.{hpp,cpp}`
- Modify: `cpp-lusearch/Terms.hpp` (no change to abstract; just confirm `Terms` allows non-`SimplifiedInvIndex`-backed concretes — header is already abstract)

`lucene::codecs::blocktree::FieldReader` (Phase 2 Task 17) is the per-field terms reader. `cpplusearch::Terms` (cpp-lusearch) is the abstract narrowed to `size`/`getDocCount`/`getSumTotalTermFreq`/`postings(BytesRef)`. New concrete bridges them.

- [ ] **Step 1: Write `LuceneTerms.hpp`**

```cpp
#ifndef CPP_LUSEARCH_LUCENE_TERMS_HPP
#define CPP_LUSEARCH_LUCENE_TERMS_HPP

#include "Terms.hpp"
#include "codecs/blocktree/FieldReader.hpp"  // cpp-common Phase 2
#include <memory>

namespace cpplusearch {

class LuceneTerms : public Terms {
 public:
  explicit LuceneTerms(std::shared_ptr<lucene::codecs::blocktree::FieldReader> field);

  int64_t size() const override;
  int64_t getDocCount() const override;
  int64_t getSumTotalTermFreq() const override;
  std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const override;

 private:
  std::shared_ptr<lucene::codecs::blocktree::FieldReader> field_;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 2: Write `LuceneTerms.cpp`**

```cpp
#include "LuceneTerms.hpp"
#include "LucenePostingsEnum.hpp"
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "index/PostingsEnum.hpp"  // cpp-common flag constants
#include <stdexcept>

namespace cpplusearch {

LuceneTerms::LuceneTerms(std::shared_ptr<lucene::codecs::blocktree::FieldReader> field)
    : field_(std::move(field)) {}

int64_t LuceneTerms::size() const {
  return field_ ? field_->size() : 0;
}

int64_t LuceneTerms::getDocCount() const {
  return field_ ? field_->getDocCount() : 0;
}

int64_t LuceneTerms::getSumTotalTermFreq() const {
  return field_ ? field_->getSumTotalTermFreq() : 0;
}

std::shared_ptr<PostingsEnum> LuceneTerms::postings(const lucene::BytesRef& term) const {
  if (!field_) return nullptr;
  auto te = field_->iterator();  // SegmentTermsEnum
  if (!te) return nullptr;
  if (!te->seekExact(term)) return nullptr;

  // Request DOCS+FREQS; positions/offsets/payloads not needed by current
  // BM25 scoring path (TermScorer uses freq() only).
  constexpr int FLAGS = lucene::index::PostingsEnum::FREQS;
  auto inner = te->postings(/*reuse=*/nullptr, FLAGS);
  if (!inner) return nullptr;
  return std::make_shared<LucenePostingsEnum>(std::move(inner));
}

}  // namespace cpplusearch
```

- [ ] **Step 3: Append to `cpp-lusearch/CMakeLists.txt`**

```cmake
add_library(cpp_lusearch_lucene_terms STATIC LuceneTerms.cpp)
target_include_directories(cpp_lusearch_lucene_terms PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_terms PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_terms PUBLIC
    cpp_lusearch_terms
    cpp_lusearch_lucene_postings_enum
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader)
```

If a `cpp_lusearch_terms` library doesn't exist, locate where `cpplusearch::Terms` is built and depend on that.

- [ ] **Step 4: Build to confirm**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 cpp_lusearch_lucene_terms 2>&1 | tail -10
```

Expected: clean. (No standalone unit test — exercised via Task 5's `LuceneSegmentReader` test.)

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/LuceneTerms.hpp cpp-lusearch/LuceneTerms.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: LuceneTerms wrapper for blocktree FieldReader (Phase 3 Task 4)"
```

---

## Task 5: `LuceneSegmentReader` skeleton + tiny_index unit test

**Files:**
- Create: `cpp-lusearch/LuceneSegmentReader.{hpp,cpp}`
- Create: `cpp-lusearch/test_lucene_segment_reader_main.cpp`

The new `LeafReader` impl. Opens one segment via the Phase 2 codec stack: reads `.si` via `Lucene90SegmentInfoFormat`, `.fnm` via `Lucene90FieldInfosFormat`, terms via `BlockTreeTermsReader`.

- [ ] **Step 1: Write `LuceneSegmentReader.hpp`**

```cpp
#ifndef CPP_LUSEARCH_LUCENE_SEGMENT_READER_HPP
#define CPP_LUSEARCH_LUCENE_SEGMENT_READER_HPP

#include "LeafReader.hpp"
#include "Term.hpp"
#include "codecs/blocktree/BlockTreeTermsReader.hpp"
#include "codecs/lucene90/Lucene90NormsProducer.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsReader.hpp"
#include "index/FieldInfos.hpp"
#include "index/SegmentCommitInfo.hpp"
#include "store/Directory.hpp"
#include <memory>
#include <string>

namespace cpplusearch {

class LuceneSegmentReader : public LeafReader {
 public:
  // Constructs by opening the segment via Lucene95Codec readers. Throws on
  // index corruption, missing files, or version mismatch.
  static std::shared_ptr<LuceneSegmentReader> open(
      std::shared_ptr<lucene::store::Directory> dir,
      std::shared_ptr<lucene::index::SegmentCommitInfo> sci);

  ~LuceneSegmentReader() override = default;

  int numDocs() const override;
  int maxDoc()  const override;
  int64_t docFreq(const lucene::Term& term) const override;
  int64_t totalTermFreq(const lucene::Term& term) const override;
  std::shared_ptr<Terms> terms(const std::string& field) const override;
  std::optional<std::string> storedField(int docId, const std::string& field) const override;

  // Per-field, per-doc norm byte. Returns 0 if the field has no norms or the
  // doc lies outside the segment.
  uint8_t normForDoc(const std::string& field, int docId) const;

 private:
  LuceneSegmentReader() = default;

  std::shared_ptr<lucene::store::Directory>                                                   dir_;
  std::shared_ptr<lucene::index::SegmentCommitInfo>                                           sci_;
  std::shared_ptr<lucene::index::FieldInfos>                                                  fieldInfos_;
  std::shared_ptr<lucene::codecs::blocktree::BlockTreeTermsReader>                            terms_;
  std::shared_ptr<lucene::codecs::lucene90::Lucene90NormsProducer>                            norms_;
  std::shared_ptr<lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsReader> stored_;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 2: Write `LuceneSegmentReader.cpp`**

```cpp
#include "LuceneSegmentReader.hpp"

#include "LuceneTerms.hpp"
#include "codecs/lucene90/Lucene90FieldInfosFormat.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"
#include "codecs/SegmentReadState.hpp"
#include "store/IOContext.hpp"

namespace cpplusearch {

std::shared_ptr<LuceneSegmentReader> LuceneSegmentReader::open(
    std::shared_ptr<lucene::store::Directory> dir,
    std::shared_ptr<lucene::index::SegmentCommitInfo> sci) {

  auto reader = std::shared_ptr<LuceneSegmentReader>(new LuceneSegmentReader());
  reader->dir_ = dir;
  reader->sci_ = sci;

  auto codec = std::make_shared<lucene::codecs::lucene95::Lucene95Codec>();
  auto si = sci->info();

  // FieldInfos.
  auto fnmFormat = codec->fieldInfosFormat();
  reader->fieldInfos_ = fnmFormat->read(dir, *si, /*segmentSuffix=*/"",
                                         lucene::store::IOContext{});

  // SegmentReadState used by postings/norms/stored producers.
  lucene::codecs::SegmentReadState srs{dir, si, reader->fieldInfos_,
                                       lucene::store::IOContext{}, /*suffix=*/""};

  // Terms — Lucene90PostingsFormat::fieldsProducer wires the
  // BlockTreeTermsReader; cast back to the concrete type.
  auto postingsFormat = codec->postingsFormat();
  auto fieldsProducer = postingsFormat->fieldsProducer(srs);
  reader->terms_ = std::dynamic_pointer_cast<
      lucene::codecs::blocktree::BlockTreeTermsReader>(fieldsProducer);
  if (!reader->terms_) {
    throw std::runtime_error("LuceneSegmentReader: PostingsFormat returned non-BlockTreeTermsReader");
  }

  // Norms.
  auto normsFormat = codec->normsFormat();
  reader->norms_ = std::dynamic_pointer_cast<
      lucene::codecs::lucene90::Lucene90NormsProducer>(normsFormat->normsProducer(srs));

  // Stored fields.
  auto sfFormat = codec->storedFieldsFormat();
  reader->stored_ = std::dynamic_pointer_cast<
      lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsReader>(
          sfFormat->fieldsReader(*dir, *si, *reader->fieldInfos_, lucene::store::IOContext{}));

  return reader;
}

int LuceneSegmentReader::numDocs() const { return sci_->info()->maxDoc(); }
int LuceneSegmentReader::maxDoc()  const { return sci_->info()->maxDoc(); }

int64_t LuceneSegmentReader::docFreq(const lucene::Term& term) const {
  if (!term.bytes) return 0;
  auto t = terms(term.field);
  if (!t) return 0;
  // Open a transient PostingsEnum just to read docFreq via cost(); a tighter
  // path is to walk SegmentTermsEnum::seekExact + docFreq() directly. Use
  // that when iterating LuceneTerms via the underlying FieldReader.
  auto fr = terms_->getField(term.field);
  if (!fr) return 0;
  auto te = fr->iterator();
  if (!te || !te->seekExact(*term.bytes)) return 0;
  return te->docFreq();
}

int64_t LuceneSegmentReader::totalTermFreq(const lucene::Term& term) const {
  if (!term.bytes) return 0;
  auto fr = terms_->getField(term.field);
  if (!fr) return 0;
  auto te = fr->iterator();
  if (!te || !te->seekExact(*term.bytes)) return 0;
  return te->totalTermFreq();
}

std::shared_ptr<Terms> LuceneSegmentReader::terms(const std::string& field) const {
  auto fr = terms_->getField(field);
  if (!fr) return nullptr;
  return std::make_shared<LuceneTerms>(fr);
}

std::optional<std::string> LuceneSegmentReader::storedField(int docId,
                                                            const std::string& field) const {
  // Filled in Task 7.
  (void)docId; (void)field;
  return std::nullopt;
}

uint8_t LuceneSegmentReader::normForDoc(const std::string& field, int docId) const {
  // Filled in Task 6.
  (void)field; (void)docId;
  return 0;
}

}  // namespace cpplusearch
```

> **NOTE on `BlockTreeTermsReader::getField`:** Phase 2 Task 17 created `BlockTreeTermsReader` with a private `fields_` map. If there's no public `getField(name) -> shared_ptr<FieldReader>` accessor, **add one** (one-liner:`std::shared_ptr<FieldReader> getField(const std::string& name) const { auto it = fields_.find(name); return it == fields_.end() ? nullptr : it->second; }`). Commit that as part of Task 5 (in the same commit as `LuceneSegmentReader`).

- [ ] **Step 3: Confirm `BlockTreeTermsReader::getField` accessor exists; add if missing**

```bash
grep -n "getField\|fields_" cpp-common/lucene/codecs/blocktree/BlockTreeTermsReader.hpp
```

If `getField` is missing, add it to `BlockTreeTermsReader.hpp` (public method). Same for `FieldReader::iterator` returning `shared_ptr<lucene::codecs::blocktree::SegmentTermsEnum>` — Phase 2 Task 17/18 already exposes `iterator()`.

- [ ] **Step 4: Write the unit test** `cpp-lusearch/test_lucene_segment_reader_main.cpp`

Use the Phase 2 `tiny_index` fixture (Java-built, 3 docs / 2 fields).

```cpp
#include "LuceneSegmentReader.hpp"
#include "LuceneTerms.hpp"
#include "PostingsEnum.hpp"
#include "Term.hpp"
#include "store/NIOFSDirectory.hpp"
#include "index/SegmentInfos.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>

int main(int argc, char** argv) {
  // Argv 1: path to Phase 2 tiny_index fixture.
  if (argc < 2) {
    std::fprintf(stderr, "usage: test_lucene_segment_reader <fixture-dir>\n");
    return 2;
  }
  std::filesystem::path fixtureDir(argv[1]);

  auto dir = std::make_shared<lucene::store::NIOFSDirectory>(fixtureDir.string());

  // Read segments_N → SegmentInfos.
  auto codec = std::make_shared<lucene::codecs::lucene95::Lucene95Codec>();
  auto codecResolver = [&codec](const std::string&) { return codec; };
  auto sis = lucene::index::SegmentInfos::readLatestCommit(dir, codecResolver);
  assert(sis->size() == 1);

  auto sci = sis->info(0);
  auto seg = cpplusearch::LuceneSegmentReader::open(dir, sci);

  // tiny_index has 3 docs, 2 fields ("contents", "path").
  assert(seg->maxDoc() == 3);
  assert(seg->numDocs() == 3);

  auto contentsTerms = seg->terms("contents");
  assert(contentsTerms);
  assert(contentsTerms->size() > 0);

  // "the" appears in docs 0 and 1 (analyzed by StandardAnalyzer).
  lucene::BytesRef the("the");
  auto pe = contentsTerms->postings(the);
  assert(pe);
  int seen = 0;
  while (pe->nextDoc() != cpplusearch::PostingsEnum::NO_MORE_DOCS) ++seen;
  assert(seen == 2);

  // path field: each doc's path is its full token (StringField).
  auto pathTerms = seg->terms("path");
  assert(pathTerms);
  assert(pathTerms->size() == 3);

  std::printf("test_lucene_segment_reader_main: 6 tests passed\n");
  return 0;
}
```

- [ ] **Step 5: Append to `cpp-lusearch/CMakeLists.txt`**

```cmake
add_library(cpp_lusearch_lucene_segment_reader STATIC LuceneSegmentReader.cpp)
target_include_directories(cpp_lusearch_lucene_segment_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_segment_reader PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_segment_reader PUBLIC
    cpp_lusearch_leaf_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_postings_enum
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_lucene90_field_infos_format
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory)

add_executable(cpp_lusearch_test_lucene_segment_reader test_lucene_segment_reader_main.cpp)
target_link_libraries(cpp_lusearch_test_lucene_segment_reader PRIVATE
    cpp_lusearch_lucene_segment_reader)
add_test(NAME cpp_lusearch_lucene_segment_reader
         COMMAND cpp_lusearch_test_lucene_segment_reader
                 ${CMAKE_SOURCE_DIR}/cpp-common/lucene/test_fixtures/tiny_index)
set_tests_properties(cpp_lusearch_lucene_segment_reader PROPERTIES LABELS "unit")
```

- [ ] **Step 6: Build + run**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 cpp_lusearch_test_lucene_segment_reader 2>&1 | tail -20
ctest -R '^cpp_lusearch_lucene_segment_reader$' --output-on-failure
```

Expected: `test_lucene_segment_reader_main: 6 tests passed`.

If `BlockTreeTermsReader::getField` was missing, the build will fail with a clear error — add the accessor to `cpp-common/lucene/codecs/blocktree/BlockTreeTermsReader.hpp`, rebuild.

- [ ] **Step 7: Commit**

```bash
git add cpp-lusearch/LuceneSegmentReader.hpp cpp-lusearch/LuceneSegmentReader.cpp \
        cpp-lusearch/test_lucene_segment_reader_main.cpp \
        cpp-lusearch/CMakeLists.txt \
        cpp-common/lucene/codecs/blocktree/BlockTreeTermsReader.hpp
git commit -m "cpp-lusearch: LuceneSegmentReader on Phase 2 codec readers (Phase 3 Task 5)"
```

---

## Task 6: Wire per-field norms

**Files:**
- Modify: `cpp-lusearch/LuceneSegmentReader.cpp` — implement `normForDoc`
- Update: `cpp-lusearch/test_lucene_segment_reader_main.cpp` — add a norms assertion

`Lucene90NormsProducer::getNorms(FieldInfo)` returns `shared_ptr<NumericDocValues>`. `NumericDocValues::advanceExact(docId) → bool`, `longValue() → int64_t`. cpp-lusearch wants the byte-level norm; cast `longValue()` to `uint8_t` (Lucene 9.x norms are 1-byte SmallFloat).

- [ ] **Step 1: Implement `LuceneSegmentReader::normForDoc`**

```cpp
uint8_t LuceneSegmentReader::normForDoc(const std::string& field, int docId) const {
  if (!norms_) return 0;
  auto fi = fieldInfos_->fieldInfo(field);
  if (!fi || fi->omitsNorms()) return 0;
  auto ndv = norms_->getNorms(*fi);
  if (!ndv) return 0;
  if (!ndv->advanceExact(docId)) return 0;
  return static_cast<uint8_t>(ndv->longValue());
}
```

- [ ] **Step 2: Extend the unit test** to assert non-zero norms on the `contents` field of `tiny_index`:

```cpp
// After existing checks:
uint8_t n = seg->normForDoc("contents", 0);
assert(n != 0);  // BM25-relevant field, norms present.

uint8_t pn = seg->normForDoc("path", 0);
// path is StringField — typically omits norms.
(void)pn;  // either 0 (omits) or nonzero (depending on Lucene config).
```

- [ ] **Step 3: Build + run + commit**

```bash
make -j4 cpp_lusearch_test_lucene_segment_reader && \
  ctest -R '^cpp_lusearch_lucene_segment_reader$' --output-on-failure 2>&1 | tail -3

git add cpp-lusearch/LuceneSegmentReader.cpp cpp-lusearch/test_lucene_segment_reader_main.cpp
git commit -m "cpp-lusearch: per-field norms via Lucene90NormsProducer (Phase 3 Task 6)"
```

Expected: tests pass; clean build.

---

## Task 7: Wire stored fields via `StoredFieldVisitor`

**Files:**
- Create: `cpp-lusearch/LuceneStoredFields.{hpp,cpp}` — visitor that captures one field's value
- Modify: `cpp-lusearch/LuceneSegmentReader.cpp` — implement `storedField`
- Update: `cpp-lusearch/test_lucene_segment_reader_main.cpp` — assert stored-field round-trip

cpp-common's `Lucene90CompressingStoredFieldsReader::visitDocument(int docId, StoredFieldVisitor&)` iterates the stored fields, calling visitor methods (`stringField`, `binaryField`, `intField`, `longField`, `floatField`, `doubleField`). Most stored fields in DaCapo are stored strings — implement a visitor that captures one field as `std::string` and ignores the rest.

- [ ] **Step 1: Write `LuceneStoredFields.hpp`**

```cpp
#ifndef CPP_LUSEARCH_LUCENE_STORED_FIELDS_HPP
#define CPP_LUSEARCH_LUCENE_STORED_FIELDS_HPP

#include "index/StoredFieldVisitor.hpp"
#include <optional>
#include <string>

namespace cpplusearch {

// Captures the value of a single named field; ignores the rest.
class CaptureFieldVisitor : public lucene::index::StoredFieldVisitor {
 public:
  explicit CaptureFieldVisitor(std::string field);

  Status needsField(const lucene::index::FieldInfo& fi) override;
  void stringField(const lucene::index::FieldInfo& fi, std::string value) override;
  void binaryField(const lucene::index::FieldInfo& fi, std::vector<uint8_t> bytes) override;
  void intField   (const lucene::index::FieldInfo& fi, int32_t value) override;
  void longField  (const lucene::index::FieldInfo& fi, int64_t value) override;
  void floatField (const lucene::index::FieldInfo& fi, float value) override;
  void doubleField(const lucene::index::FieldInfo& fi, double value) override;

  bool found() const { return found_; }
  std::string take() { return std::move(captured_); }

 private:
  std::string field_;
  bool        found_ = false;
  std::string captured_;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 2: Write `LuceneStoredFields.cpp`**

```cpp
#include "LuceneStoredFields.hpp"
#include "index/FieldInfo.hpp"
#include <cstdio>
#include <utility>

namespace cpplusearch {

CaptureFieldVisitor::CaptureFieldVisitor(std::string field) : field_(std::move(field)) {}

CaptureFieldVisitor::Status CaptureFieldVisitor::needsField(
    const lucene::index::FieldInfo& fi) {
  return fi.getName() == field_ ? Status::YES : Status::NO;
}

void CaptureFieldVisitor::stringField(const lucene::index::FieldInfo&, std::string v) {
  captured_ = std::move(v);
  found_ = true;
}

void CaptureFieldVisitor::binaryField(const lucene::index::FieldInfo&, std::vector<uint8_t> b) {
  captured_.assign(reinterpret_cast<const char*>(b.data()), b.size());
  found_ = true;
}

void CaptureFieldVisitor::intField(const lucene::index::FieldInfo&, int32_t v) {
  captured_ = std::to_string(v);
  found_ = true;
}

void CaptureFieldVisitor::longField(const lucene::index::FieldInfo&, int64_t v) {
  captured_ = std::to_string(v);
  found_ = true;
}

void CaptureFieldVisitor::floatField(const lucene::index::FieldInfo&, float v) {
  char buf[32]; std::snprintf(buf, sizeof(buf), "%g", v);
  captured_ = buf;
  found_ = true;
}

void CaptureFieldVisitor::doubleField(const lucene::index::FieldInfo&, double v) {
  char buf[32]; std::snprintf(buf, sizeof(buf), "%g", v);
  captured_ = buf;
  found_ = true;
}

}  // namespace cpplusearch
```

- [ ] **Step 3: Implement `LuceneSegmentReader::storedField`**

```cpp
#include "LuceneStoredFields.hpp"

std::optional<std::string> LuceneSegmentReader::storedField(int docId,
                                                            const std::string& field) const {
  if (!stored_) return std::nullopt;
  CaptureFieldVisitor v(field);
  stored_->visitDocument(docId, v);
  if (!v.found()) return std::nullopt;
  return v.take();
}
```

- [ ] **Step 4: Append CMake**

```cmake
add_library(cpp_lusearch_lucene_stored_fields STATIC LuceneStoredFields.cpp)
target_include_directories(cpp_lusearch_lucene_stored_fields PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_stored_fields PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_stored_fields PUBLIC
    cpp_common_lucene_compressing_stored_fields)
```

And update `cpp_lusearch_lucene_segment_reader` to depend on it:

```cmake
target_link_libraries(cpp_lusearch_lucene_segment_reader PUBLIC
    ...                                 # existing deps
    cpp_lusearch_lucene_stored_fields)
```

- [ ] **Step 5: Extend the unit test**

```cpp
// After norms checks:
auto path0 = seg->storedField(0, "path");
assert(path0.has_value());
assert(*path0 == "doc1");  // FixtureBuilder.java set d1.path = "doc1".

auto missing = seg->storedField(0, "no_such_field");
assert(!missing.has_value());
```

- [ ] **Step 6: Build + commit**

```bash
make -j4 cpp_lusearch_test_lucene_segment_reader && \
  ctest -R '^cpp_lusearch_lucene_segment_reader$' --output-on-failure 2>&1 | tail -3

git add cpp-lusearch/LuceneStoredFields.hpp cpp-lusearch/LuceneStoredFields.cpp \
        cpp-lusearch/LuceneSegmentReader.cpp cpp-lusearch/test_lucene_segment_reader_main.cpp \
        cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: stored-field access via CaptureFieldVisitor (Phase 3 Task 7)"
```

Expected: tests pass.

---

## Task 8: `DirectoryReader` — multi-segment entry point

**Files:**
- Create: `cpp-lusearch/DirectoryReader.{hpp,cpp}`
- Create: `cpp-lusearch/test_directory_reader_main.cpp`

The entry point. `DirectoryReader::open(path)` constructs a `Lucene95Codec`, opens the directory, reads `segments_N`, and constructs one `LuceneSegmentReader` per segment. Exposes a `leaves()` accessor for `IndexSearcher` to iterate.

- [ ] **Step 1: Write `DirectoryReader.hpp`**

```cpp
#ifndef CPP_LUSEARCH_DIRECTORY_READER_HPP
#define CPP_LUSEARCH_DIRECTORY_READER_HPP

#include "IndexReader.hpp"
#include "LuceneSegmentReader.hpp"
#include <memory>
#include <string>
#include <vector>

namespace cpplusearch {

class DirectoryReader : public IndexReader {
 public:
  static std::shared_ptr<DirectoryReader> open(const std::string& dirPath);

  ~DirectoryReader() override = default;

  int numDocs() const override;
  int maxDoc()  const override;
  int64_t docFreq(const lucene::Term& term) const override;
  int64_t totalTermFreq(const lucene::Term& term) const override;
  std::optional<std::string> storedField(int globalDocId, const std::string& field) const override;

  const std::vector<std::shared_ptr<LuceneSegmentReader>>& leaves() const { return segments_; }
  // docBase[i] = first global docID in segments_[i]. segments[i] holds
  // [docBase[i], docBase[i] + segments_[i]->maxDoc()).
  const std::vector<int>& docBases() const { return docBases_; }

 private:
  DirectoryReader() = default;
  std::vector<std::shared_ptr<LuceneSegmentReader>> segments_;
  std::vector<int>                                  docBases_;
  int                                               totalDocs_ = 0;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 2: Write `DirectoryReader.cpp`**

```cpp
#include "DirectoryReader.hpp"
#include "store/NIOFSDirectory.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"
#include "index/SegmentInfos.hpp"

namespace cpplusearch {

std::shared_ptr<DirectoryReader> DirectoryReader::open(const std::string& dirPath) {
  auto dir = std::make_shared<lucene::store::NIOFSDirectory>(dirPath);
  auto codec = std::make_shared<lucene::codecs::lucene95::Lucene95Codec>();
  auto codecResolver = [&codec](const std::string&) { return codec; };
  auto sis = lucene::index::SegmentInfos::readLatestCommit(dir, codecResolver);

  auto self = std::shared_ptr<DirectoryReader>(new DirectoryReader());
  for (size_t i = 0; i < sis->size(); ++i) {
    auto sci = sis->info(static_cast<int>(i));
    auto seg = LuceneSegmentReader::open(dir, sci);
    self->docBases_.push_back(self->totalDocs_);
    self->totalDocs_ += seg->maxDoc();
    self->segments_.push_back(std::move(seg));
  }
  return self;
}

int DirectoryReader::numDocs() const { return totalDocs_; }
int DirectoryReader::maxDoc()  const { return totalDocs_; }

int64_t DirectoryReader::docFreq(const lucene::Term& term) const {
  int64_t sum = 0;
  for (const auto& s : segments_) sum += s->docFreq(term);
  return sum;
}

int64_t DirectoryReader::totalTermFreq(const lucene::Term& term) const {
  int64_t sum = 0;
  for (const auto& s : segments_) sum += s->totalTermFreq(term);
  return sum;
}

std::optional<std::string> DirectoryReader::storedField(int globalDocId,
                                                        const std::string& field) const {
  for (size_t i = 0; i < segments_.size(); ++i) {
    int base = docBases_[i];
    int max  = base + segments_[i]->maxDoc();
    if (globalDocId >= base && globalDocId < max) {
      return segments_[i]->storedField(globalDocId - base, field);
    }
  }
  return std::nullopt;
}

}  // namespace cpplusearch
```

- [ ] **Step 3: Write the unit test**

```cpp
// test_directory_reader_main.cpp
#include "DirectoryReader.hpp"
#include "PostingsEnum.hpp"
#include "Term.hpp"
#include <cassert>
#include <cstdio>

int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "usage: %s <fixture-dir>\n", argv[0]); return 2; }
  auto reader = cpplusearch::DirectoryReader::open(argv[1]);
  // multi_segment fixture has 20 docs / 4 segments.
  assert(reader->numDocs() == 20);
  assert(reader->leaves().size() == 4);
  assert(reader->docBases().size() == 4);
  assert(reader->docBases()[0] == 0);
  // Last segment's last doc should be at globalDocId 19.
  int lastBase = reader->docBases().back();
  int lastSize = reader->leaves().back()->maxDoc();
  assert(lastBase + lastSize == 20);

  // path field stored on each doc.
  auto p0 = reader->storedField(0, "path");
  assert(p0.has_value());
  auto p19 = reader->storedField(19, "path");
  assert(p19.has_value());

  std::printf("test_directory_reader_main: 6 tests passed\n");
  return 0;
}
```

- [ ] **Step 4: CMake**

```cmake
add_library(cpp_lusearch_directory_reader STATIC DirectoryReader.cpp)
target_include_directories(cpp_lusearch_directory_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_directory_reader PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_lusearch_directory_reader PUBLIC
    cpp_lusearch_index_reader
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_segment_infos
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_fs_directory)

add_executable(cpp_lusearch_test_directory_reader test_directory_reader_main.cpp)
target_link_libraries(cpp_lusearch_test_directory_reader PRIVATE cpp_lusearch_directory_reader)
add_test(NAME cpp_lusearch_directory_reader
         COMMAND cpp_lusearch_test_directory_reader
                 ${CMAKE_SOURCE_DIR}/cpp-common/lucene/test_fixtures/multi_segment)
set_tests_properties(cpp_lusearch_directory_reader PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build + run + commit**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 cpp_lusearch_test_directory_reader && \
  ctest -R '^cpp_lusearch_directory_reader$' --output-on-failure 2>&1 | tail -3

git add cpp-lusearch/DirectoryReader.hpp cpp-lusearch/DirectoryReader.cpp \
        cpp-lusearch/test_directory_reader_main.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: DirectoryReader multi-segment entry point (Phase 3 Task 8)"
```

Expected: 6/6 pass.

---

## Task 9: Multi-segment `IndexSearcher`

**Files:**
- Modify: `cpp-lusearch/IndexSearcher.{hpp,cpp}` — accept `DirectoryReader` (or any `IndexReader` exposing `leaves()`); iterate per-segment.

The existing `IndexSearcher` is hard-wired to one `SegmentReader`. The multi-segment variant iterates `DirectoryReader::leaves()`, accumulates per-segment scores into a global `TopDocs` collector, and re-bases docIDs with `docBases()`.

- [ ] **Step 1: Inspect existing `IndexSearcher`**

```bash
grep -n "SegmentReader\|leaves\|TopScoreDocCollector" cpp-lusearch/IndexSearcher.{hpp,cpp}
```

- [ ] **Step 2: Add a `DirectoryReader`-accepting overload of `search`**

In `IndexSearcher.hpp`, add a constructor or static factory that takes a `shared_ptr<DirectoryReader>`. In the implementation, run the existing per-segment search loop over each leaf and merge the priority queues. Re-base doc IDs by adding `docBases()[i]` to each ScoreDoc's docID.

The existing single-segment `IndexSearcher` ctor stays in place for backward compat; mark legacy use behind `#ifdef CPP_LUSEARCH_LEGACY_FORMAT`.

The actual code depends on the existing IndexSearcher structure — read it first, mirror Lucene's `IndexSearcher.search(Query, int)` over a `LeafReaderContext` list.

- [ ] **Step 3: Update existing tests** to drive `DirectoryReader` — check existing `test_index_searcher_main.cpp`. It loads via `SimplifiedInvIndex::load`; add a sibling test or branch that loads via `DirectoryReader::open`.

- [ ] **Step 4: Build + run all tests**

```bash
make -j4 && ctest -R '^cpp_lusearch_' --output-on-failure 2>&1 | tail -10
```

Expected: clean.

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/IndexSearcher.hpp cpp-lusearch/IndexSearcher.cpp cpp-lusearch/test_index_searcher_main.cpp
git commit -m "cpp-lusearch: multi-segment IndexSearcher via DirectoryReader (Phase 3 Task 9)"
```

---

## Task 10: Build a DaCapo `small` fixture

**Files:**
- Create: `cpp-lusearch/test_fixtures/dacapo_small/` (Java-built lusearch index)
- Create: `cpp-lusearch/test_fixtures/dacapo_small.queries.txt` (query set)
- Create: `cpp-lusearch/test_fixtures/dacapo_small.java.expected.tsv` (Java reference TopDocs)
- Create: `cpp-lusearch/test_fixtures/build_fixture.sh` (regeneration script)

DaCapo `lusearch -s small` already produces a search corpus of ~2k documents. Re-use the DaCapo runner to materialize the index and the query set, then run Java lusearch once to capture the reference output.

- [ ] **Step 1: Identify the DaCapo lusearch index path**

Run DaCapo `luindex -s small` once and note where the resulting Lucene index lands:

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
java -jar dacapo-23.11-MR2-chopin.jar -s small -n 1 luindex
ls -d /tmp/dacapo-* 2>/dev/null | head -3
# DaCapo by default writes to the system tmp dir under dacapo-luindex/.
```

Identify the directory containing `segments_N` + `_*.cfs`/`*.fdt`/etc. Copy it to `cpp-lusearch/test_fixtures/dacapo_small/`.

- [ ] **Step 2: Capture the canonical query set**

`dacapo-23.11-MR2-chopin/dat/lusearch/queries.txt` (or similar) contains the canonical lusearch queries. Copy it to `cpp-lusearch/test_fixtures/dacapo_small.queries.txt`.

If the queries file is bundled in the jar, extract:

```bash
unzip -p dacapo-23.11-MR2-chopin.jar dat/lusearch/queries.txt > cpp-lusearch/test_fixtures/dacapo_small.queries.txt
```

- [ ] **Step 3: Run Java lusearch reference once and capture output**

```bash
java -jar dacapo-23.11-MR2-chopin.jar -s small -n 1 lusearch \
     --print-callback=lusearch.out  # or whatever DaCapo's output flag is
mv /tmp/dacapo-lusearch/lusearch.out cpp-lusearch/test_fixtures/dacapo_small.java.expected.tsv
```

If DaCapo's output isn't directly usable, write a tiny Java driver `RunLusearchReference.java` mirroring the DaCapo lusearch search loop (load index via `DirectoryReader.open`, parse `queries.txt`, run each query via `IndexSearcher.search(query, 10)`, dump TopDocs as TSV `query\tterm\trank\tdocId\tscore` matching cpp-lusearch's existing TSV format in `main.cpp`). Drop it in `cpp-lusearch/test_fixtures/RunLusearchReference.java` and commit.

- [ ] **Step 4: Write `build_fixture.sh`** documenting regeneration:

```bash
#!/usr/bin/env bash
# Regenerate dacapo_small fixture. Run from repo root.
set -euo pipefail
cd "$(dirname "$0")/../.."  # -> benchmarks/
mkdir -p cpp-lusearch/test_fixtures/dacapo_small
java -jar dacapo-23.11-MR2-chopin.jar -s small -n 1 luindex
cp -r /tmp/dacapo-luindex-output/. cpp-lusearch/test_fixtures/dacapo_small/
javac -cp dacapo-23.11-MR2-chopin.jar cpp-lusearch/test_fixtures/RunLusearchReference.java
java  -cp dacapo-23.11-MR2-chopin.jar:cpp-lusearch/test_fixtures \
     RunLusearchReference \
     cpp-lusearch/test_fixtures/dacapo_small \
     cpp-lusearch/test_fixtures/dacapo_small.queries.txt \
     > cpp-lusearch/test_fixtures/dacapo_small.java.expected.tsv
echo "Fixture regenerated."
```

- [ ] **Step 5: Commit fixtures**

```bash
git add cpp-lusearch/test_fixtures/dacapo_small/ \
        cpp-lusearch/test_fixtures/dacapo_small.queries.txt \
        cpp-lusearch/test_fixtures/dacapo_small.java.expected.tsv \
        cpp-lusearch/test_fixtures/RunLusearchReference.java \
        cpp-lusearch/test_fixtures/build_fixture.sh
git commit -m "cpp-lusearch: DaCapo small lusearch fixture + Java reference (Phase 3 Task 10)"
```

If running DaCapo locally is slow, the implementer may defer the regeneration tooling and just commit the captured artifacts; mark `build_fixture.sh` as `# TODO(Phase 3 followup): regeneration script` if needed.

---

## Task 11: `main.cpp` — open via `DirectoryReader::open`

**Files:**
- Modify: `cpp-lusearch/main.cpp`

The existing main loads `SimplifiedInvIndex::load(dir)` and constructs a `SegmentReader` over it. Switch to `DirectoryReader::open(dir)` and pass that to `IndexSearcher`. Wrap the legacy path behind `#ifdef CPP_LUSEARCH_LEGACY_FORMAT` so the simplified loader can be retired in Task 13.

- [ ] **Step 1: Identify the open call**

```bash
grep -n "SimplifiedInvIndex::load\|SegmentReader\|IndexSearcher" cpp-lusearch/main.cpp
```

- [ ] **Step 2: Replace the open path**

```cpp
#include "DirectoryReader.hpp"
// ...
auto reader = cpplusearch::DirectoryReader::open(index_dir);
cpplusearch::IndexSearcher searcher(reader);  // new ctor from Task 9
```

Wrap the old code in `#ifdef CPP_LUSEARCH_LEGACY_FORMAT` blocks rather than deleting it.

- [ ] **Step 3: Build + run main against the dacapo_small fixture**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
make -j4 cpp_lusearch
mkdir -p /tmp/cpp_lusearch_out
./cpp-lusearch/cpp_lusearch \
  ../cpp-lusearch/test_fixtures/dacapo_small \
  ../cpp-lusearch/test_fixtures/dacapo_small.queries.txt \
  /tmp/cpp_lusearch_out \
  --threads 1 --top-n 10
cat /tmp/cpp_lusearch_out/lusearch.out0 | head -20
```

Expected: TSV output with `query\tterm\trank\tdocId\tscore` per row. The docID column will be different from Java's (Lucene-internal docID isn't stable across runs unless ordering is preserved); the diff is by canonical doc identifier (`path` field) per design spec §7.3 — that comes in Task 12.

- [ ] **Step 4: Commit**

```bash
git add cpp-lusearch/main.cpp
git commit -m "cpp-lusearch: main.cpp opens via DirectoryReader (Phase 3 Task 11)"
```

---

## Task 12: Update `test_lusearch_equivalence.py` — four-way gate

**Files:**
- Modify: `cpp-lusearch/test_lusearch_equivalence.py`

The pytest harness currently drives the simplified-format equivalence check. Phase 3 expands it to four-way:

| Writer | Reader | Test cell |
|---|---|---|
| Java luindex | Java lusearch | reference (already captured in `dacapo_small.java.expected.tsv`) |
| Java luindex | cpp-lusearch | this phase's main gate |
| cpp-luindex  | Java lusearch | Phase 7+ |
| cpp-luindex  | cpp-lusearch | Phase 9 |

For Phase 3, only cell 2 must pass. The harness:

1. Runs `cpp_lusearch` on `cpp-lusearch/test_fixtures/dacapo_small/` with `dacapo_small.queries.txt` → captures `lusearch.out0` (TSV).
2. Reads `dacapo_small.java.expected.tsv`.
3. Joins both on `(query, term, rank)` then compares:
   - Map docID → `path` field in both runs (using cpp-lusearch's main, dump path-per-docID side-table during the run; same for Java).
   - Top-10 set agreement: 100%, allowing tie reordering only when scores agree within 1e-6.
   - BM25 score agreement within 1e-6 (same tolerance used for c-luindex).

- [ ] **Step 1: Decide on canonical-id mapping mechanism**

Each side must emit `(query, term, rank, canonical_id, score)` not `(query, term, rank, docId, score)`. Two options:
- **Option A (preferred):** extend cpp-lusearch's `main.cpp` to look up each result docID's `path` field via `DirectoryReader::storedField(docId, "path")` and write that as the canonical id. Same change in `RunLusearchReference.java`. Output format becomes `query\tterm\trank\tpath\tscore`.
- **Option B:** post-process the TSV to map docID → path via a separate pass over the index.

Pick A — simpler, keeps tooling self-contained.

In `cpp-lusearch/main.cpp`, replace the `doc_id` column with `path` lookup:

```cpp
auto p = reader->storedField(doc_id, "path");
write_tsv_row(out_raw, query_file, term, rank,
              p.value_or("<missing>"), score);
```

Adjust the `write_tsv_row` signature accordingly.

Same modification in `RunLusearchReference.java`.

- [ ] **Step 2: Rewrite `test_lusearch_equivalence.py`**

Replace the simplified-format cells with the new gate:

```python
"""
Phase 3 four-way equivalence gate.

Runs cpp-lusearch on a Java-built index and compares its TopDocs against a
Java reference run. Equivalence rules per spec §7.3:
  - Top-10 sets agree by canonical id (path field).
  - Per-result BM25 score within 1e-6 of Java.
  - Tie reordering allowed only when scores agree within 1e-6.
"""
import csv
import math
import pathlib
import subprocess

import pytest

REPO_ROOT       = pathlib.Path(__file__).resolve().parents[2]
FIXTURE         = REPO_ROOT / "cpp-lusearch" / "test_fixtures" / "dacapo_small"
QUERIES         = REPO_ROOT / "cpp-lusearch" / "test_fixtures" / "dacapo_small.queries.txt"
JAVA_EXPECTED   = REPO_ROOT / "cpp-lusearch" / "test_fixtures" / "dacapo_small.java.expected.tsv"
CPP_OUT_DIR     = REPO_ROOT / "build" / "cpp-lusearch" / "_test_lusearch_out"

CPP_LUSEARCH    = REPO_ROOT / "build" / "cpp-lusearch" / "cpp_lusearch"

SCORE_EPS = 1e-6

def _read_tsv(path):
    rows = []
    with path.open() as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                continue
            parts = line.split("\t")
            if len(parts) != 5:
                continue  # skip the zero-hit rows
            q, term, rank, ident, score = parts
            rows.append({
                "q": q, "term": term, "rank": int(rank),
                "ident": ident, "score": float(score),
            })
    return rows

def _by_query(rows):
    out = {}
    for r in rows:
        key = (r["q"], r["term"])
        out.setdefault(key, []).append(r)
    for k in out:
        out[k].sort(key=lambda r: r["rank"])
    return out

def test_phase3_gate():
    CPP_OUT_DIR.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [str(CPP_LUSEARCH), str(FIXTURE), str(QUERIES),
         str(CPP_OUT_DIR), "--threads", "1", "--top-n", "10"],
        check=True,
    )
    cpp_rows  = _read_tsv(CPP_OUT_DIR / "lusearch.out0")
    java_rows = _read_tsv(JAVA_EXPECTED)

    cpp_by  = _by_query(cpp_rows)
    java_by = _by_query(java_rows)

    assert cpp_by.keys() == java_by.keys(), \
        f"query/term sets differ: cpp-only={set(cpp_by) - set(java_by)} java-only={set(java_by) - set(cpp_by)}"

    failures = []
    for key in sorted(java_by.keys()):
        cpp_top  = cpp_by[key]
        java_top = java_by[key]
        if len(cpp_top) != len(java_top):
            failures.append(f"{key}: top-K size differs cpp={len(cpp_top)} java={len(java_top)}")
            continue

        # Set agreement.
        cpp_set  = {r["ident"] for r in cpp_top}
        java_set = {r["ident"] for r in java_top}
        if cpp_set != java_set:
            failures.append(f"{key}: top-K set differs cpp={sorted(cpp_set)} java={sorted(java_set)}")
            continue

        # Per-rank check, allowing tie-reordering when scores agree within EPS.
        cpp_by_id  = {r["ident"]: r for r in cpp_top}
        for jr in java_top:
            cr = cpp_by_id[jr["ident"]]
            if not math.isclose(cr["score"], jr["score"], abs_tol=SCORE_EPS):
                failures.append(
                    f"{key} ident={jr['ident']}: score mismatch "
                    f"cpp={cr['score']:.6f} java={jr['score']:.6f}"
                )

    assert not failures, "\n".join(failures[:30])
```

- [ ] **Step 3: Run the gate**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
make -j4 cpp_lusearch
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc
python3 -m pytest benchmarks/cpp-lusearch/test_lusearch_equivalence.py -v
```

Expected: gate passes. If failures: each failing assertion identifies the divergent (query, term) pair and whether it's a set or score mismatch — debug from there.

Common failure modes:
- BM25 parameters differ (k1, b) — check `cpp-lusearch/BM25Similarity.{hpp,cpp}` matches Java's defaults.
- Norm encoding differs — check `Lucene90NormsProducer` byte values are read raw (not re-encoded).
- StandardAnalyzer differences — Phase 3 uses Java-built indexes so analyzer mismatch shouldn't apply for terms from the index, but the **query** path on cpp-lusearch may tokenize differently. Verify queries.txt entries match Java's tokenization (they're typically already-lowercased single terms in DaCapo).

- [ ] **Step 4: Commit**

```bash
git add cpp-lusearch/test_lusearch_equivalence.py cpp-lusearch/main.cpp
git commit -m "cpp-lusearch: four-way gate test (Phase 3 Task 12)"
```

---

## Task 13: Retire `SimplifiedInvIndex` behind `CPP_LUSEARCH_LEGACY_FORMAT`

**Files:**
- Modify: `cpp-lusearch/CMakeLists.txt` — gate simplified-format targets behind `CPP_LUSEARCH_LEGACY_FORMAT`
- Modify: `cpp-lusearch/SimplifiedInvIndex.{hpp,cpp}` — wrap header content
- Modify: `cpp-lusearch/Terms.hpp`/`PostingsEnum.hpp` — wrap `SimplifiedInvIndexTerms` / `SimplifiedInvIndexPostingsEnum` declarations
- Modify: `cpp-lusearch/test_simplified_invindex_main.cpp` — gate

After Task 12 passes, the simplified-format path is no longer the validated entry point. Don't delete yet — keep it behind a build flag until Phase 9. This task gates everything cleanly.

- [ ] **Step 1: Add `CPP_LUSEARCH_LEGACY_FORMAT` option to `cpp-lusearch/CMakeLists.txt`**

Near the top of the file:

```cmake
option(CPP_LUSEARCH_LEGACY_FORMAT "Build the simplified-format reader path" OFF)
if(CPP_LUSEARCH_LEGACY_FORMAT)
    add_compile_definitions(CPP_LUSEARCH_LEGACY_FORMAT)
endif()
```

- [ ] **Step 2: Gate the simplified-format library targets**

```cmake
if(CPP_LUSEARCH_LEGACY_FORMAT)
    add_library(cpp_lusearch_simplified_invindex STATIC SimplifiedInvIndex.cpp)
    # ... existing simplified-format targets ...
    add_executable(cpp_lusearch_test_simplified_invindex test_simplified_invindex_main.cpp)
    target_link_libraries(cpp_lusearch_test_simplified_invindex PRIVATE
        cpp_lusearch_simplified_invindex)
    add_test(NAME cpp_lusearch_simplified_invindex
             COMMAND cpp_lusearch_test_simplified_invindex)
endif()
```

- [ ] **Step 3: Gate header content in `SimplifiedInvIndex.hpp`**

Wrap the entire header body in `#ifdef CPP_LUSEARCH_LEGACY_FORMAT ... #endif`. Also gate `SimplifiedInvIndexTerms` declarations in `Terms.hpp` and `SimplifiedInvIndexPostingsEnum` in `PostingsEnum.hpp`.

- [ ] **Step 4: Gate `SimplifiedInvIndex` `#include`s in `SegmentReader.{hpp,cpp}` and any other consumers**

Wrap with `#ifdef CPP_LUSEARCH_LEGACY_FORMAT`. The `SegmentReader` class itself stays — but its existing `SimplifiedInvIndex`-backed ctor is gated.

If `SegmentReader` (the legacy class) is no longer reachable when `CPP_LUSEARCH_LEGACY_FORMAT` is OFF, gate the entire class declaration. The code path that previously instantiated it is now `LuceneSegmentReader` from Task 5.

- [ ] **Step 5: Build with default (legacy OFF) and confirm everything still compiles + tests pass**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 2>&1 | tail -10
ctest -R '^cpp_(common_lucene|lusearch)_' --output-on-failure 2>&1 | tail -10
```

Expected: clean build, all unit tests pass (legacy ones excluded since they're no longer compiled).

- [ ] **Step 6: Commit**

```bash
git add cpp-lusearch/CMakeLists.txt \
        cpp-lusearch/SimplifiedInvIndex.hpp cpp-lusearch/SimplifiedInvIndex.cpp \
        cpp-lusearch/SegmentReader.hpp cpp-lusearch/SegmentReader.cpp \
        cpp-lusearch/Terms.hpp cpp-lusearch/PostingsEnum.hpp \
        cpp-lusearch/test_simplified_invindex_main.cpp
git commit -m "cpp-lusearch: retire SimplifiedInvIndex behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13)"
```

---

## Task 14: Phase 3 exit summary + Makefile target

**Files:**
- Modify: top-level `Makefile` — add `test-cpp-lusearch-phase3` target
- Create: `cpp-lusearch/PHASE3_EXIT.md` — exit summary

- [ ] **Step 1: Add Makefile target**

```makefile
.PHONY: test-cpp-lusearch-phase3
test-cpp-lusearch-phase3:
	@echo "Running cpp-lusearch Phase 3 retrofit tests..."
	cd benchmarks/build && cmake .. && $(MAKE) -j4 \
	  cpp_lusearch_test_lucene_postings_enum \
	  cpp_lusearch_test_lucene_segment_reader \
	  cpp_lusearch_test_directory_reader \
	  cpp_lusearch
	cd benchmarks/build && ctest --output-on-failure -R '^cpp_lusearch_(lucene_postings_enum|lucene_segment_reader|directory_reader)$$'
	@echo "Running Phase 3 four-way gate (pytest)..."
	$(PYTHON) -m pytest benchmarks/cpp-lusearch/test_lusearch_equivalence.py -v
	@echo "Phase 3 gate: PASS"
```

- [ ] **Step 2: Run umbrella target end-to-end**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc
make test-cpp-lucene
make test-cpp-lucene-phase2
make test-cpp-lusearch-phase3
```

All three should pass.

- [ ] **Step 3: Write `cpp-lusearch/PHASE3_EXIT.md`**

Sections (use `cpp-common/lucene/PHASE2_EXIT.md` as a template):

- **Goal recap** — cpp-lusearch reads Java-built Lucene 9.7.0 indexes via the cpp-common Phase 2 codec stack.
- **Delivered scope** — list each task 1-14 with artifact path or test name.
- **Tests passing** — counts for cpp-common Phase 1 + Phase 2, cpp-lusearch unit tests, the four-way gate pytest.
- **Known follow-ups / deferred:**
  - The legacy `SimplifiedInvIndex` path is gated behind `CPP_LUSEARCH_LEGACY_FORMAT` and slated for deletion in Phase 9.
  - Phase 3 only validates cell 2 (Java luindex × cpp-lusearch). Cells 3, 4 require cpp-luindex (Phases 4-9).
  - Sparse norms (`IndexedDISI`) still stubbed — DaCapo small uses dense norms only; a corpus needing sparse norms would currently throw on read.
  - `IntersectTermsEnum` still stubbed — not used by DaCapo lusearch.
- **Phase 4 starting point** — write-side codec90: `Lucene90PostingsWriter`, `BlockTreeTermsWriter`, FST builder + `NodeHash`, `CompressingStoredFieldsWriter`, `Lucene90NormsConsumer`, segment/field-info writers.
- **Files added** — by directory tree.
- **Commit history** — `git log --oneline | grep "Phase 3"` last 14-18 commits.

- [ ] **Step 4: Commit**

```bash
git add Makefile cpp-lusearch/PHASE3_EXIT.md
git commit -m "cpp-lusearch: Phase 3 exit summary + test-cpp-lusearch-phase3 target (Phase 3 Task 14)"
```

---

## Phase 3 completion checklist

Before declaring Phase 3 done:

- [ ] All cpp-common Phase 1 tests pass: `make test-cpp-lucene` → 12/12.
- [ ] All cpp-common Phase 2 tests pass: `make test-cpp-lucene-phase2` → 21 unit + 2 fixture walks.
- [ ] All new cpp-lusearch unit tests pass: `cpp_lusearch_test_lucene_postings_enum`, `_lucene_segment_reader`, `_directory_reader` plus the existing `_index_searcher`/`_term_query`/`_term_scorer`/etc. surface (rewired off `SimplifiedInvIndex`).
- [ ] Phase 3 four-way gate test passes on `dacapo_small` fixture.
- [ ] Legacy simplified-format code is gated, not deleted.
- [ ] `cpp-lusearch/PHASE3_EXIT.md` committed.

If all pass: Phase 3 is done. Invoke `/superpowers:writing-plans` to produce the Phase 4 plan (write-side codec90).

---

## Notes for executors

- **Per-class STATIC library convention** is critical — the cpp-common Phase 1+2 build relies on it, and cpp-lusearch follows the same pattern. Don't consolidate into a single archive.
- **Forward declarations preferred in headers** — full includes only when a class member of that type is held by value. Phase 1 retro taught us the cost of include blowup.
- **`cpp_common_lucene_lucene95_codec` is the read-side codec** — it's the concrete `Codec` returning the Lucene90 format readers. Use this in `LuceneSegmentReader::open` and `DirectoryReader::open`.
- **Lucene 9.x is little-endian on disk** — the cpp readers handle this correctly; just pass through. The codec headers/footers are big-endian (already handled in `CodecUtil`).
- **clangd diagnostics vs. compile errors** — clangd in this tree often emits stale `std::optional` / `std::filesystem` / `file not found` errors. Trust `make -j4` and `ctest` over the IDE.
- **Ignore `c-lusearch/test_lusearch_equivalence.py` modifications in `git status`** — those came in from earlier sessions and are unrelated to Phase 3.
- **`alloc_track.cpp` instrumentation** stays in cpp-lusearch's `main.cpp` — Phase 3 doesn't change it, but the per-class allocation counts will look different now (real Lucene readers vs. simplified format) — that's expected and is part of the study's data.
