# cpp-luindex Phase 2 — Read-Side Codec Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Port Lucene 9.7.0's read-side codec90 — postings reader, block-tree terms reader, FST traversal, stored-fields reader, norms producer, plus all the codec abstracts and format-specific reader halves. At the end of Phase 2, cpp code can open a Java-produced Lucene index and enumerate its terms, postings, stored fields, and norms byte-for-byte correctly. Phase 3 then retrofits cpp-lusearch to use this path.

**Architecture:** Class-by-class C++17 transliteration of Lucene 9.7.0 Java source (vendored at `cpp-lusearch/upstream/lucene-9.7.0/`). A3 fidelity rules from the design spec §4: Java classes → `shared_ptr`-held C++ classes with virtual dispatch; Java primitive arrays stay primitive (`std::vector<int>`, `uint8_t*`); abstract classes become pure-virtual bases; static singletons become Meyers function-local statics.

Phase 1 primitives (`cpp-common/lucene/store/`, `util/`, `util/packed/`) are the foundation — every Phase 2 class sits on top of them.

**Tech Stack:** C++17, CMake 3.16+, zlib (for Deflate decompression), Phase 1 static libs (linked transitively via `cpp_common_lucene_fs_directory`, `_bytes_ref_hash`, `_direct_packed`, `_monotonic_packed`).

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` (§6.2 Phase 2, §9 risks)
- Phase 1 exit: `cpp-common/lucene/PHASE1_EXIT.md`
- Vendored Lucene: `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/`
  - `codecs/CodecUtil.java`
  - `codecs/Codec.java`, `PostingsFormat.java`, `StoredFieldsFormat.java`, `NormsFormat.java`, `FieldInfosFormat.java`, `SegmentInfoFormat.java`, `CompoundFormat.java`
  - `codecs/lucene90/Lucene90Codec.java`, `Lucene90PostingsFormat.java`, `Lucene90PostingsReader.java`, `ForUtil.java`, `PForUtil.java`, `Lucene90SkipReader.java`, `Lucene90ScoreSkipReader.java`
  - `codecs/lucene90/Lucene90NormsFormat.java`, `Lucene90NormsProducer.java`
  - `codecs/lucene90/Lucene90SegmentInfoFormat.java`, `Lucene90FieldInfosFormat.java`
  - `codecs/lucene90/Lucene90CompoundFormat.java`, `Lucene90CompoundReader.java`
  - `codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.java`, `Lucene90CompressingStoredFieldsReader.java`
  - `codecs/compressing/LZ4.java`, `LZ4WithPresetDictDecompressor.java` (or mode class)
  - `codecs/blocktree/BlockTreeTermsReader.java`, `FieldReader.java`, `SegmentTermsEnum.java`, `SegmentTermsEnumFrame.java`, `Stats.java`, `IntersectTermsEnum.java`
  - `util/fst/FST.java`, `FSTEnum.java`, `BytesRefFSTEnum.java`, `Outputs.java`, `ByteSequenceOutputs.java`, `BytesStore.java`, `FSTStore.java`, `OffHeapFSTStore.java`
  - `index/IndexOptions.java`, `DocValuesType.java`, `FieldInfo.java`, `FieldInfos.java`, `SegmentInfo.java`, `SegmentInfos.java`, `SegmentCommitInfo.java`
  - `index/IndexFileNames.java`

**Fidelity rules** (enforced throughout — from design spec §4):
1. Java class → `class X` held via `shared_ptr<X>`. Primitive arrays (`int[]`, `byte[]`, `long[]`) → `std::vector<T>` or raw `T*`.
2. Abstract + interface → pure-virtual C++ base.
3. Final fields → `const` fields where ergonomic.
4. Static singletons → Meyers function-local statics.
5. Exceptions: `lucene::IOException` / `CorruptIndexException` / `IndexFormatTooOldException` / `IndexFormatTooNewException` hierarchy.
6. Each class in its own header/cpp, in the namespace mirroring Java's package (`lucene::codecs::lucene90`, `lucene::util::fst`, `lucene::index`, etc.).
7. `CodecUtil.checkHeader` / `checkFooter` MUST be byte-exact with Lucene — checksum mismatch must throw `CorruptIndexException` with the same message formatting.

---

## File structure after this plan

**Created in `cpp-common/lucene/codecs/`:**
- `CodecUtil.{hpp,cpp}` — header/footer/checksum validation
- `Codec.{hpp,cpp}` (abstract)
- `PostingsFormat.{hpp,cpp}`, `StoredFieldsFormat.{hpp,cpp}`, `NormsFormat.{hpp,cpp}`, `FieldInfosFormat.{hpp,cpp}`, `SegmentInfoFormat.{hpp,cpp}`, `CompoundFormat.{hpp,cpp}`, `TermVectorsFormat.{hpp,cpp}`, `LiveDocsFormat.{hpp,cpp}`, `PointsFormat.{hpp,cpp}` (all abstract)
- `FieldsProducer.{hpp,cpp}` (abstract — PostingsFormat's read output)
- `NormsProducer.{hpp,cpp}` (abstract)
- `StoredFieldsReader.{hpp,cpp}` (abstract)

**Created in `cpp-common/lucene/codecs/blocktree/`:**
- `BlockTreeTermsReader.{hpp,cpp}`
- `FieldReader.{hpp,cpp}`
- `SegmentTermsEnum.{hpp,cpp}`
- `SegmentTermsEnumFrame.{hpp,cpp}`
- `IntersectTermsEnum.{hpp,cpp}` (stub)
- `Stats.{hpp,cpp}`

**Created in `cpp-common/lucene/codecs/lucene90/`:**
- `Lucene90Codec.{hpp,cpp}`
- `Lucene90PostingsFormat.{hpp,cpp}`, `Lucene90PostingsReader.{hpp,cpp}`, `PushPostingsWriterBase.hpp` (decl only — writer side in Phase 4)
- `ForUtil.{hpp,cpp}`, `PForUtil.{hpp,cpp}`
- `Lucene90SkipReader.{hpp,cpp}`, `Lucene90ScoreSkipReader.{hpp,cpp}`
- `BlockDocsEnum.{hpp,cpp}`, `EverythingEnum.{hpp,cpp}` (concrete PostingsEnum impls)
- `Lucene90NormsFormat.{hpp,cpp}`, `Lucene90NormsProducer.{hpp,cpp}`
- `Lucene90SegmentInfoFormat.{hpp,cpp}`, `Lucene90FieldInfosFormat.{hpp,cpp}`
- `Lucene90CompoundFormat.{hpp,cpp}`, `Lucene90CompoundReader.{hpp,cpp}`

**Created in `cpp-common/lucene/codecs/lucene90/compressing/`:**
- `CompressingStoredFieldsFormat.{hpp,cpp}`, `CompressingStoredFieldsReader.{hpp,cpp}`
- `LZ4.{hpp,cpp}`
- `DeflateDecompressor.{hpp,cpp}`

**Created in `cpp-common/lucene/util/fst/`:**
- `Outputs.{hpp,cpp}` (abstract)
- `ByteSequenceOutputs.{hpp,cpp}`
- `BytesStore.{hpp,cpp}`
- `FST.{hpp,cpp}`
- `FSTEnum.{hpp,cpp}`
- `BytesRefFSTEnum.{hpp,cpp}`

**Created in `cpp-common/lucene/index/`:**
- `IndexOptions.hpp`, `DocValuesType.hpp` (enum classes)
- `FieldInfo.{hpp,cpp}`, `FieldInfos.{hpp,cpp}`
- `SegmentInfo.{hpp,cpp}`, `SegmentInfos.{hpp,cpp}`, `SegmentCommitInfo.{hpp,cpp}`
- `IndexFileNames.{hpp,cpp}`
- `PostingsEnum.hpp`, `TermsEnum.hpp`, `Terms.hpp`, `Fields.hpp` (abstract) — some may already exist in cpp-lusearch; check and extend rather than duplicate
- `NumericDocValues.hpp` (abstract) — norms producer returns these

**Created in `cpp-common/lucene/test_fixtures/`:**
- `FixtureBuilder.java` — Java util to build the golden indexes Phase 2 tests consume
- `DumpAll.java` — Java util to dump an index's terms/postings/stored/norms canonically
- `tiny_index/` — 3 docs, 2 fields (committed as binary bytes + a README)
- `multi_segment/` — 20 docs, 4 segments
- `shakespeare_small/` — first 100 docs of the DaCapo corpus

**Test binaries (each per-task like Phase 1):**
`cpp_common_lucene_test_codec_util`, `_segment_infos_read`, `_field_infos_read`, `_compound_read`, `_fst_read`, `_fst_enum`, `_for_util`, `_postings_reader`, `_skip_reader`, `_blocktree_terms_reader`, `_norms_producer`, `_lz4_decompress`, `_deflate_decompress`, `_stored_fields_reader`, `_phase2_fixture_walk`.

**Modified:**
- `cpp-common/lucene/CMakeLists.txt` — one new STATIC library per class (per convention).

---

## Exit criterion (spec §6.2)

Phase 2 is done when all three hold:

1. **Fixture read-through:** cpp readers open each of the three Level 2 fixtures (`tiny_index/`, `multi_segment/`, `shakespeare_small/`) and walk every term, every posting, every stored field, every norm value. The canonical dump produced by `cpp_common_lucene_test_phase2_fixture_walk` is bit-exact against the Java-produced dump from `DumpAll.java` on the same fixture.
2. **All 15 Phase 2 unit test binaries green** via `make test-cpp-lucene-phase2` (new umbrella).
3. **No regression in Phase 1 tests** — `make test-cpp-lucene` still passes all 12 primitive tests.

---

## Task 1: CodecUtil + IndexFileNames

**Files:**
- `cpp-common/lucene/codecs/CodecUtil.{hpp,cpp}`
- `cpp-common/lucene/index/IndexFileNames.{hpp,cpp}`
- `cpp-common/lucene/test_codec_util_main.cpp`

**Reference Java:** `upstream/.../codecs/CodecUtil.java`, `index/IndexFileNames.java`. Port these `CodecUtil` methods: `checkIndexHeader(IndexInput, expectedCodec, minVersion, maxVersion, expectedID, expectedSuffix)`, `writeIndexHeader` (decl only — writer in Phase 4), `retrieveChecksum`, `checkFooter`, `footerLength`, `readBEInt`, `readBELong`. Constants: `CODEC_MAGIC=0x3fd76c17`, `FOOTER_MAGIC=~CODEC_MAGIC`.

Port these `IndexFileNames` methods: `segmentFileName(segment, suffix, ext)`, `stripExtension`, `stripSegmentName`, `parseGeneration`, `parseSegmentName`. Constants: `SEGMENTS="segments"`, `PENDING_SEGMENTS="pending_segments"`.

- [ ] **Step 1: Write failing test** `cpp-common/lucene/test_codec_util_main.cpp`

```cpp
#include "codecs/CodecUtil.hpp"
#include "index/IndexFileNames.hpp"
#include "store/BufferedIndexOutput.hpp"
#include "store/BufferedChecksumIndexInput.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace lucene::store;
using namespace lucene::codecs;
using namespace lucene::index;

namespace {
class VectorOutput : public BufferedIndexOutput {
 public:
  std::vector<uint8_t> sink;
  explicit VectorOutput(std::string name) : BufferedIndexOutput(name, name) {}
  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    if (static_cast<int64_t>(sink.size()) < pos + static_cast<int64_t>(len)) sink.resize(pos + len);
    std::memcpy(sink.data() + pos, buf, len);
  }
  void close() override { flush(); }
};
class VectorInput : public IndexInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos_ = 0;
  explicit VectorInput(const std::vector<uint8_t>& s) : IndexInput("test"), src(s) {}
  uint8_t readByte() override {
    if (pos_ >= src.size()) throw EOFException("VectorInput EOF");
    return src[pos_++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    std::memcpy(dst, src.data() + pos_, n); pos_ += n;
  }
  int64_t getFilePointer() const override { return pos_; }
  void seek(int64_t p) override { pos_ = p; }
  int64_t length() const override { return src.size(); }
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw UnsupportedOperationException("test slice");
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<VectorInput>(src); c->pos_ = pos_; return c;
  }
  void close() override {}
};
}

static void test_header_footer_roundtrip() {
  VectorOutput out("t");
  const int version = 2;
  const std::string codec = "MyCodec";
  const std::string suffix = "";
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; i++) id[i] = static_cast<uint8_t>(i);

  CodecUtil::writeIndexHeader(out, codec, version, id.data(), suffix);
  out.writeInt(static_cast<int32_t>(0xDEADBEEF));
  CodecUtil::writeFooter(out);
  out.close();

  auto in = std::make_shared<VectorInput>(out.sink);
  int v = CodecUtil::checkIndexHeader(*in, codec, version, version, id.data(), suffix);
  assert(v == version);
  assert(in->readInt() == static_cast<int32_t>(0xDEADBEEF));
  CodecUtil::checkFooter(*in);
}

static void test_segment_filenames() {
  assert(IndexFileNames::segmentFileName("_0", "", "si") == "_0.si");
  assert(IndexFileNames::segmentFileName("_5", "Lucene90_0", "tim") == "_5_Lucene90_0.tim");
  assert(IndexFileNames::stripExtension("_0.si") == "_0");
  assert(IndexFileNames::parseSegmentName("_0_Lucene90_0.tim") == "_0");
  assert(IndexFileNames::parseSegmentName("_0.si") == "_0");
}

int main() {
  test_header_footer_roundtrip();
  test_segment_filenames();
  std::printf("test_codec_util_main: all 2 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `CodecUtil.hpp`**

```cpp
#pragma once

#include <cstdint>
#include <string>

namespace lucene::store { class IndexInput; class IndexOutput; class DataOutput; }

namespace lucene::codecs {

class CodecUtil {
 public:
  static constexpr int CODEC_MAGIC = 0x3fd76c17;
  static constexpr int FOOTER_MAGIC = ~CODEC_MAGIC;
  static constexpr int FOOTER_LENGTH = 16;

  static void writeIndexHeader(lucene::store::DataOutput& out, const std::string& codec,
                                int version, const uint8_t* id16, const std::string& suffix);
  static int checkIndexHeader(lucene::store::IndexInput& in, const std::string& expectedCodec,
                               int minVersion, int maxVersion,
                               const uint8_t* expectedID, const std::string& expectedSuffix);
  static int64_t retrieveChecksum(lucene::store::IndexInput& in);
  static void checkFooter(lucene::store::IndexInput& in);
  static void writeFooter(lucene::store::IndexOutput& out);
  static int64_t footerLength() { return FOOTER_LENGTH; }
};

}  // namespace lucene::codecs
```

- [ ] **Step 3: Write `CodecUtil.cpp`** — port `upstream/.../codecs/CodecUtil.java`. Key invariants:
  - Header: `writeBEInt(CODEC_MAGIC)` + `writeString(codec)` + `writeInt(version)` + `writeBytes(id16, 16)` + `writeString(suffix)`.
  - Footer: `writeBEInt(FOOTER_MAGIC)` + `writeInt(0)` + `writeLong(crc)` where `crc` is the running checksum from `IndexOutput::getChecksum()`.
  - `checkIndexHeader` throws `CorruptIndexException` on mismatch and `IndexFormatTooOldException`/`IndexFormatTooNewException` on version-out-of-range, with Java-exact message formatting.
  - `checkFooter` reads the 16-byte footer, verifies magic, compares expected CRC (computed via a wrapping `BufferedChecksumIndexInput` — caller passes a `ChecksumIndexInput` when calling `checkFooter`, same as Java).

- [ ] **Step 4: Write `IndexFileNames.{hpp,cpp}`** — port `upstream/.../index/IndexFileNames.java`. Methods to port: `segmentFileName`, `stripExtension`, `stripSegmentName`, `parseSegmentName`, `parseGeneration`. Constants: `SEGMENTS`, `PENDING_SEGMENTS`, `CODEC_FILE_PATTERN` (skip — not used by readers).

- [ ] **Step 5: Append to CMakeLists.txt**

```cmake
# CodecUtil (Phase 2 Task 1a).
add_library(cpp_common_lucene_codec_util STATIC codecs/CodecUtil.cpp)
target_include_directories(cpp_common_lucene_codec_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_codec_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_codec_util PUBLIC
    cpp_common_lucene_checksum_io cpp_common_lucene_fs_directory)

# IndexFileNames (Phase 2 Task 1b).
add_library(cpp_common_lucene_index_file_names STATIC index/IndexFileNames.cpp)
target_include_directories(cpp_common_lucene_index_file_names PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_index_file_names PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_codec_util test_codec_util_main.cpp)
target_link_libraries(cpp_common_lucene_test_codec_util PRIVATE
    cpp_common_lucene_codec_util cpp_common_lucene_index_file_names)
target_compile_options(cpp_common_lucene_test_codec_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_codec_util COMMAND cpp_common_lucene_test_codec_util)
set_tests_properties(cpp_common_lucene_codec_util PROPERTIES LABELS "unit")
```

You may need to create `cpp-common/lucene/codecs/.gitkeep` and `cpp-common/lucene/index/.gitkeep` first if those subdirs don't yet exist.

- [ ] **Step 6: Build + run**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build && cmake .. && make cpp_common_lucene_test_codec_util -j4 && ./cpp-common/lucene/cpp_common_lucene_test_codec_util
```

Expected: `test_codec_util_main: all 2 tests passed`

- [ ] **Step 7: Commit**

```bash
git add cpp-common/lucene/codecs cpp-common/lucene/index \
        cpp-common/lucene/test_codec_util_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/codecs: CodecUtil + IndexFileNames (Phase 2 Task 1)"
```

---

## Task 2: Codec + format abstracts

**Files:**
- `cpp-common/lucene/codecs/Codec.{hpp,cpp}`
- `cpp-common/lucene/codecs/PostingsFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/StoredFieldsFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/NormsFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/FieldInfosFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/SegmentInfoFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/CompoundFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/TermVectorsFormat.hpp`  (header-only stub)
- `cpp-common/lucene/codecs/LiveDocsFormat.hpp`  (header-only stub)
- `cpp-common/lucene/codecs/PointsFormat.hpp`  (header-only stub)
- `cpp-common/lucene/codecs/FieldsProducer.{hpp,cpp}`
- `cpp-common/lucene/codecs/NormsProducer.{hpp,cpp}`
- `cpp-common/lucene/codecs/StoredFieldsReader.{hpp,cpp}`

**Reference Java:** Each class has a direct counterpart under `upstream/.../codecs/`. Read each `.java` file; port the abstract class verbatim. Skip writer-side methods (e.g. `Codec::postingsFormat` returns the read-capable format; `normsFormat`, `storedFieldsFormat`, etc.). Writer-creation methods (`fieldsConsumer`, `normsConsumer`, etc.) are deferred to Phase 4.

Key signatures (representative — read the Java source and match exactly):

```cpp
// Codec.hpp
class Codec {
 public:
  virtual ~Codec() = default;
  virtual const std::string& name() const = 0;
  virtual std::shared_ptr<PostingsFormat> postingsFormat() const = 0;
  virtual std::shared_ptr<StoredFieldsFormat> storedFieldsFormat() const = 0;
  virtual std::shared_ptr<NormsFormat> normsFormat() const = 0;
  virtual std::shared_ptr<FieldInfosFormat> fieldInfosFormat() const = 0;
  virtual std::shared_ptr<SegmentInfoFormat> segmentInfoFormat() const = 0;
  virtual std::shared_ptr<CompoundFormat> compoundFormat() const = 0;
  virtual std::shared_ptr<TermVectorsFormat> termVectorsFormat() const = 0;
  virtual std::shared_ptr<LiveDocsFormat> liveDocsFormat() const = 0;
  virtual std::shared_ptr<PointsFormat> pointsFormat() const = 0;
  // DocValuesFormat deferred — Lucene90DocValues covered at minimum by norms path
};
```

`PostingsFormat::fieldsProducer(SegmentReadState)` returns `shared_ptr<FieldsProducer>`.
`NormsFormat::normsProducer(SegmentReadState)` returns `shared_ptr<NormsProducer>`.
`StoredFieldsFormat::fieldsReader(Directory, SegmentInfo, FieldInfos, IOContext)` returns `shared_ptr<StoredFieldsReader>`.
`FieldInfosFormat::read(Directory, SegmentInfo, segmentSuffix, IOContext)` returns `shared_ptr<FieldInfos>`.
`SegmentInfoFormat::read(Directory, segmentName, segmentID, IOContext)` returns `shared_ptr<SegmentInfo>`.
`CompoundFormat::getCompoundReader(Directory, SegmentInfo, IOContext)` returns `shared_ptr<Directory>`.

`SegmentReadState` is a struct holding `directory`, `segmentInfo`, `fieldInfos`, `context`, `segmentSuffix` — declare in `codecs/SegmentReadState.hpp` (header-only). Same for `SegmentWriteState` but writer-side is Phase 4 so header-only placeholder OK.

- [ ] **Steps 1–3:** Write each `.hpp` (many) mirroring the Java source. Empty `.cpp` files for vtable anchoring.

- [ ] **Step 4:** Declare corresponding abstract read-output classes:
  - `FieldsProducer` — extends `Fields` (which comes from cpp-lusearch — may already exist; verify). Virtual `close()`, `checkIntegrity()`, `getMergeInstance()`.
  - `NormsProducer` — `getNorms(FieldInfo)` returns `NumericDocValues`; plus `close()`, `checkIntegrity()`.
  - `StoredFieldsReader` — `visitDocument(int docID, StoredFieldVisitor)`; plus `clone()`, `close()`, `checkIntegrity()`.

Check cpp-lusearch for existing `Fields`, `NumericDocValues`, `StoredFieldVisitor` — if present, include; otherwise declare minimal abstracts (`checkIntegrity()` is a simple `virtual void`).

- [ ] **Step 5:** Append per-class STATIC libs to CMakeLists.txt following Phase 1 convention. Libraries that depend only on other abstract headers have no `.cpp` sources (make them INTERFACE libs, or use a one-line `.cpp` as vtable anchor — pick the cpp-lusearch established convention). Grep `grep -n "INTERFACE\|STATIC" cpp-common/lucene/CMakeLists.txt` to confirm the pattern.

- [ ] **Step 6:** Build `make -j4`. No new test binary (all abstract).

- [ ] **Step 7:** Commit.

```bash
git add cpp-common/lucene/codecs/ cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/codecs: Codec + format abstracts (Phase 2 Task 2)"
```

---

## Task 3: index/ value types — IndexOptions, DocValuesType, FieldInfo, FieldInfos

**Files:**
- `cpp-common/lucene/index/IndexOptions.hpp`
- `cpp-common/lucene/index/DocValuesType.hpp`
- `cpp-common/lucene/index/FieldInfo.{hpp,cpp}`
- `cpp-common/lucene/index/FieldInfos.{hpp,cpp}`

**Reference Java:** `upstream/.../index/IndexOptions.java`, `DocValuesType.java`, `FieldInfo.java`, `FieldInfos.java`.

`IndexOptions` and `DocValuesType` are Java enums — port as `enum class` in C++.

`FieldInfo` has many fields (name, number, storeTermVectors, omitNorms, indexOptions, indexDocValues, docValuesGen, attributes, pointDimensionCount, vectorDimension, isSoftDeletesField, etc.). Port the constructor and all accessor methods. For this phase, ignore points + vectors accessors (return 0 / empty string).

`FieldInfos` holds a `vector<FieldInfo>` and maps name→FieldInfo, number→FieldInfo. Methods: `fieldInfo(name)`, `fieldInfo(number)`, `size()`, `hasNorms()`, `hasDocValues()`, `hasFreq()`, `hasProx()`, `hasOffsets()`, `iterator()`. Constructor takes `vector<FieldInfo>`; validates uniqueness.

- [ ] **Step 1: Write failing test** `cpp-common/lucene/test_field_infos_main.cpp` — construct a handful of FieldInfo by hand, wrap in FieldInfos, verify lookups by name and number, and verify `hasNorms`/`hasFreq`/`hasProx`/`hasOffsets` compute correctly from the individual FieldInfo flags.

- [ ] **Steps 2-4:** Write headers + cpps. Keep FieldInfo small — it's mostly fields + getters.

- [ ] **Step 5:** Append CMake targets + test binary + `add_test`.

- [ ] **Step 6:** Build + run test. Expected: `test_field_infos_main: all N tests passed`.

- [ ] **Step 7:** Commit.

---

## Task 4: SegmentInfo + SegmentInfos + SegmentCommitInfo

**Files:**
- `cpp-common/lucene/index/SegmentInfo.{hpp,cpp}`
- `cpp-common/lucene/index/SegmentInfos.{hpp,cpp}`
- `cpp-common/lucene/index/SegmentCommitInfo.{hpp,cpp}`

**Reference Java:** `upstream/.../index/SegmentInfo.java`, `SegmentInfos.java`, `SegmentCommitInfo.java`.

`SegmentInfo` fields: `dir`, `name`, `maxDoc`, `isCompoundFile`, `codec`, `diagnostics`, `id` (16 bytes), `attributes`, `indexSort`. Defer `indexSort` (Sort class) — not used by DaCapo.

`SegmentInfos` holds: `generation`, `lastGeneration`, `version`, `counter`, `vector<SegmentCommitInfo>`, `minSegmentLuceneVersion`, `indexCreatedVersionMajor`, `luceneVersion`, `userData`. Has `read(Directory)` static factory that reads the `segments_N` file.

`SegmentCommitInfo` wraps a `SegmentInfo` plus `delGen`, `delCount`, `fieldInfosGen`, `docValuesGen`. For DaCapo (no deletes) these are 0/-1.

**Reader scope:** Only port the read-side. `SegmentInfos::read` + `SegmentInfo` ctor from deserialized fields.

- [ ] Steps 1-7 follow the standard pattern: failing test (deserialize a tiny hand-built segments_N byte stream), headers, cpps, CMake, build, commit.

Test can construct a hand-built `segments_N` buffer matching Lucene 9.7.0's format exactly (read the Java writer side to determine the bytes), round-trip through `SegmentInfos::read`. Defer the Lucene90 *format* parsing to Task 5 — this task is the *value type* only.

---

## Task 5: Lucene90SegmentInfoFormat reader

**Files:**
- `cpp-common/lucene/codecs/lucene90/Lucene90SegmentInfoFormat.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/lucene90/Lucene90SegmentInfoFormat.java`.

This is a concrete `SegmentInfoFormat` that reads a `.si` file. Wire format:
- Codec header: `"Lucene90SegmentInfo"`, version 0, segment ID (16 bytes), suffix ""
- Lucene version (writeString minor) + index created version major (VInt) + max doc (Int) + isCompoundFile (byte) + diagnostics (map string→string) + attributes (map string→string) + indexSort (present byte + sort fields; for DaCapo always 0 sort fields)
- Footer

`read(dir, segmentName, segmentID, IOContext)` opens `{segmentName}.si`, validates header with `CodecUtil::checkIndexHeader`, reads fields, validates footer, constructs and returns `SegmentInfo`.

- [ ] Test: build a hand-crafted `.si` stream and round-trip.
- [ ] Implement class. Full transliteration of the Java `read` method.
- [ ] CMake target, build, commit.

---

## Task 6: Lucene90FieldInfosFormat reader

**Files:**
- `cpp-common/lucene/codecs/lucene90/Lucene90FieldInfosFormat.{hpp,cpp}`
- `cpp-common/lucene/test_field_infos_format_main.cpp`

**Reference Java:** `upstream/.../codecs/lucene90/Lucene90FieldInfosFormat.java`.

Reads `.fnm` files. Header `"Lucene90FieldInfos"`. Emits a `FieldInfos` from the byte stream.

Wire format per field: `name` (String), `number` (VInt), bits (byte with storeTermVector, omitNorms, storePayloads, softDeletesField flags), indexOptions (byte), docValues type (byte), docValuesGen (Long), attributes (map string→string), point config (4 VInts), vector config (2 VInts + similarity byte). Skip points and vectors safely for DaCapo.

- [ ] Test: `FixtureBuilder.java` produces a simple .fnm; cpp reads; assert round-trip. Or use a hand-crafted byte buffer. Prefer the FixtureBuilder approach since the file is small — but Task 24 builds FixtureBuilder, so for Task 6 use hand-crafted bytes.

---

## Task 7: Lucene90CompoundFormat reader + Lucene90CompoundReader

**Files:**
- `cpp-common/lucene/codecs/lucene90/Lucene90CompoundFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/Lucene90CompoundReader.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/lucene90/Lucene90CompoundFormat.java`, `Lucene90CompoundReader.java`.

CompoundFormat bundles multiple files into two files: `.cfs` (data) + `.cfe` (entries). `Lucene90CompoundReader` is a `Directory` subclass that exposes each entry as a sliced `IndexInput` over the `.cfs`. Key: `openInput(name)` reads the entry offset from the `.cfe` map and returns `cfsInput->slice(name, offset, length)`.

- [ ] Test: skippable for Phase 2 unless a fixture uses compound files. DaCapo luindex DOES produce compound segments for small segments by default. Test: point at the multi_segment fixture's `_0.cfs`+`_0.cfe`, open a known entry (e.g., `_0.si`), verify the sliced read returns expected bytes.

Note: `CompoundReader`'s `Directory` implementation stubs out all write/delete/rename/sync methods as `throw UnsupportedOperationException` (compound segment files are read-only once written).

---

## Task 8: fst/Outputs + ByteSequenceOutputs + BytesStore

**Files:**
- `cpp-common/lucene/util/fst/Outputs.{hpp,cpp}`
- `cpp-common/lucene/util/fst/ByteSequenceOutputs.{hpp,cpp}`
- `cpp-common/lucene/util/fst/BytesStore.{hpp,cpp}`

**Reference Java:** `upstream/.../util/fst/Outputs.java`, `ByteSequenceOutputs.java`, `BytesStore.java`.

`Outputs<T>` is a templated abstract in Java; in C++ make it generic via a non-templated abstract with `Output = shared_ptr<void>` OR specialize on the single concrete type we actually need (`BytesRef`). **Recommendation:** specialize. Port only `ByteSequenceOutputs` which uses `BytesRef` as its output type. Methods to port: `common`, `subtract`, `add`, `write`, `read`, `readFinalOutput`, `getNoOutput`, `outputToString`.

`BytesStore` is the backing byte array for FST nodes — supports seek, read, random access. It's logically similar to `ByteBlockPool` but with explicit position addressing. Port its `read` API (Phase 4 adds write API).

- [ ] Test: construct an Outputs instance, round-trip a `BytesRef` via `write` + `read` through a `BytesStore`.

---

## Task 9: fst/FST (read-only)

**Files:**
- `cpp-common/lucene/util/fst/FST.{hpp,cpp}`

**Reference Java:** `upstream/.../util/fst/FST.java`.

FST is a finite state transducer — the core data structure behind the terms index. This is the hardest single class in Phase 2. Port:
- Arc struct (label, output, nextFinalOutput, target, flags, nextArc, etc.)
- FST ctor from `DataInput` (reads magic, version, inputType, outputs, bytes/node counts, then the serialized FST bytes into a BytesStore)
- `getFirstArc`, `readFirstTargetArc`, `readNextArc`, `findTargetArc` — core traversal primitives
- `readArcs(node)` — used by enumeration

Flags: `BIT_FINAL_ARC`, `BIT_LAST_ARC`, `BIT_TARGET_NEXT`, `BIT_STOP_NODE`, `BIT_ARC_HAS_OUTPUT`, `BIT_ARC_HAS_FINAL_OUTPUT`, etc. (all constants in Java).

Output type: parameterize on the concrete `Outputs` (we're using `ByteSequenceOutputs`).

- [ ] Test: build an FST in Java via `FSTCompiler` with a known term set, write its serialization to a file, read in cpp via FST ctor, do simple `findTargetArc` calls and confirm. This requires the `FixtureBuilder` infrastructure — for Phase 2 Task 9, hand-build the FST bytes instead if possible, or defer the full test to after Task 24.

**Scope note:** This class is ~1000 lines in Java. Plan budget: 1 full session.

---

## Task 10: fst/FSTEnum + BytesRefFSTEnum

**Files:**
- `cpp-common/lucene/util/fst/FSTEnum.{hpp,cpp}`
- `cpp-common/lucene/util/fst/BytesRefFSTEnum.{hpp,cpp}`

**Reference Java:** `upstream/.../util/fst/FSTEnum.java`, `BytesRefFSTEnum.java`.

FSTEnum is the traversal machinery (advances by one label at a time, with backtracking). `BytesRefFSTEnum` wraps it for BytesRef-keyed output types.

- [ ] Test: build an FST with terms ["abc", "abd", "xyz"], use BytesRefFSTEnum to iterate in sorted order, verify each step returns expected (term, output).

---

## Task 11: ForUtil (128-int block decoder)

**Files:**
- `cpp-common/lucene/codecs/lucene90/ForUtil.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/gen_ForUtil.py` (copied verbatim from `upstream/.../codecs/lucene90/gen_ForUtil.py`)
- `cpp-common/lucene/test_for_util_main.cpp`

**Reference Java:** `upstream/.../codecs/lucene90/ForUtil.java` (auto-generated; the generator is `gen_ForUtil.py`).

ForUtil decodes 128-int blocks packed at a fixed bits-per-value. The Java class is auto-generated: `gen_ForUtil.py` emits `ForUtil.java`. We do the equivalent: adapt `gen_ForUtil.py` to emit `ForUtil.cpp` (modify its output templates minimally — the logic is identical). Commit both the generator and the generated file.

Public methods on ForUtil: `decode(int bitsPerValue, DataInput in, long[] ints)` — expands 128 packed ints into `ints[0..128)`.

**Fidelity:** byte-for-byte parity with Java — same packing scheme, same unrolled loops. Off-by-one here = silently wrong search results downstream.

- [ ] Step 1: Copy `gen_ForUtil.py` to `cpp-common/lucene/codecs/lucene90/gen_ForUtil.py`. Adapt to emit C++ (mechanically: change `{package/class declaration}`, change `long[]` → `int64_t*`, change `throws IOException` → no-op, change `final` → `const`, change method signatures accordingly). Output: `ForUtil.cpp` (header can be hand-written).
- [ ] Step 2: Run the generator. Commit its output (`ForUtil.cpp`).
- [ ] Step 3: Test: produce a 128-int block with known values at bpv=7 (or any width), pack via a Java reference (or hand-compute), and verify cpp `decode` reproduces. Hand-computing is tedious; easier to use a Java test fixture: run `upstream`-side Java, capture bytes, commit as test fixture under `cpp-common/lucene/test_fixtures/for_util/`.
- [ ] Step 4: Commit generator + generated code + fixture bytes + test.

**Budget:** 1 session. Adapting the gen script is mostly mechanical but the generated file is ~2000 lines.

---

## Task 12: PForUtil

**Files:**
- `cpp-common/lucene/codecs/lucene90/PForUtil.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/lucene90/PForUtil.java`.

PForUtil = "Patched Frame Of Reference" — wraps ForUtil with exception-handling for outlier large values. Short class (~150 lines).

Methods: `decode(DataInput, long[] ints)` — reads the exception count, base bits-per-value, then ForUtil.decode, then patches exceptions.

- [ ] Test: similar to ForUtil — round-trip a block with a known exception pattern.

---

## Task 13: Lucene90SkipReader + Lucene90ScoreSkipReader

**Files:**
- `cpp-common/lucene/codecs/lucene90/Lucene90SkipReader.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/Lucene90ScoreSkipReader.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/lucene90/Lucene90SkipReader.java`, `Lucene90ScoreSkipReader.java`.

MultiLevelSkipListReader-based skip data for posting list traversal. `ScoreSkipReader` additionally reads per-block max-impacts (score upper bounds) used by BlockMaxWAND.

- [ ] Test: hand-build a tiny skip list, verify `skipTo(target)` advances correctly.

---

## Task 14: Lucene90PostingsFormat + Lucene90PostingsReader

**Files:**
- `cpp-common/lucene/codecs/lucene90/Lucene90PostingsFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/Lucene90PostingsReader.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/PushPostingsWriterBase.hpp` (decl only; stubs writer-side for Phase 4)

**Reference Java:** `upstream/.../codecs/lucene90/Lucene90PostingsFormat.java`, `Lucene90PostingsReader.java`, `PushPostingsWriterBase.java`.

`Lucene90PostingsReader` opens `.doc`, `.pos`, `.pay` files. `Lucene90PostingsFormat::fieldsProducer(SegmentReadState)` wires a PostingsReader into a `BlockTreeTermsReader` (implemented in Task 17) and returns the terms dictionary as the FieldsProducer.

Constants: CURRENT_VERSION, file extensions, BLOCK_SIZE=128.

- [ ] Step 1: Test is deferred — a pure PostingsReader test needs hand-crafted `.doc/.pos/.pay` bytes which is tedious. Instead, write the reader and gate integration test on Task 24 (fixture walk).
- [ ] Step 2: Implement reader class. Header declares `newTermState()`, `init(IndexInput, SegmentReadState)`, `decodeTerm()`, `postings(FieldInfo, BlockTermState, PostingsEnum, flags)` — returns a fresh BlockDocsEnum or EverythingEnum depending on requested flags. This is large (~400 lines).
- [ ] Step 3: Commit.

---

## Task 15: BlockDocsEnum + EverythingEnum (concrete PostingsEnum)

**Files:**
- `cpp-common/lucene/codecs/lucene90/BlockDocsEnum.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/EverythingEnum.{hpp,cpp}`

**Reference Java:** inside `Lucene90PostingsReader.java` (both are inner classes; in C++ make them file-scope classes inside the `lucene90` namespace).

`BlockDocsEnum` iterates doc IDs + freqs (no positions/offsets). `EverythingEnum` additionally tracks positions, offsets, payloads. Both consume 128-int blocks via `PForUtil::decode`, skip via `Lucene90SkipReader`, and expose `nextDoc`/`advance`/`freq`/`docID`/`cost`.

- [ ] Test deferred to Task 24.
- [ ] Implement both classes. Big — ~600 lines combined.
- [ ] Commit.

---

## Task 16: blocktree/Stats

**Files:**
- `cpp-common/lucene/codecs/blocktree/Stats.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/blocktree/Stats.java`.

Short (~100 lines). Holds per-field terms-dictionary statistics (block count, floor subblocks, output bytes, arcs, etc.). Read from `.tim` metadata section.

- [ ] Steps 1-7 standard.

---

## Task 17: BlockTreeTermsReader + FieldReader

**Files:**
- `cpp-common/lucene/codecs/blocktree/BlockTreeTermsReader.{hpp,cpp}`
- `cpp-common/lucene/codecs/blocktree/FieldReader.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/blocktree/BlockTreeTermsReader.java`, `FieldReader.java`.

`BlockTreeTermsReader` opens `.tim` (terms dict) and `.tip` (terms index = FST). It's a `FieldsProducer` — iterating it yields per-field `Terms` views. Per-field, it holds a `FieldReader` with the FST, term range, and stats.

`FieldReader::iterator()` returns a `SegmentTermsEnum` (Task 18).

Key: the `.tip` file is a series of FSTs, one per field. `BlockTreeTermsReader` reads the per-field metadata, mmaps the FST bytes, and constructs FST + FieldReader.

- [ ] Test deferred to Task 24.
- [ ] Implement. Big — ~500 lines combined.
- [ ] Commit.

---

## Task 18: SegmentTermsEnum + SegmentTermsEnumFrame

**Files:**
- `cpp-common/lucene/codecs/blocktree/SegmentTermsEnum.{hpp,cpp}`
- `cpp-common/lucene/codecs/blocktree/SegmentTermsEnumFrame.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/blocktree/SegmentTermsEnum.java`, `SegmentTermsEnumFrame.java`.

`SegmentTermsEnum` walks a single field's terms via the FST + per-block term suffix bytes from the `.tim` file. Frames are the block-stack entries during recursive descent.

Methods to port: `next()`, `seekExact(BytesRef)`, `seekCeil(BytesRef)`, `term()`, `ord()`, `docFreq()`, `totalTermFreq()`, `postings(PostingsEnum, flags)`, `impacts(flags)`.

- [ ] Big — ~700 lines combined.

---

## Task 19: IntersectTermsEnum (stub)

**Files:**
- `cpp-common/lucene/codecs/blocktree/IntersectTermsEnum.hpp`
- `cpp-common/lucene/codecs/blocktree/IntersectTermsEnum.cpp`

**Reference Java:** `upstream/.../codecs/blocktree/IntersectTermsEnum.java`.

DaCapo lusearch doesn't use automaton-prefix queries, so implement as a stub that throws `UnsupportedOperationException` on every method. Full port deferred to a future phase.

**Note:** `BlockTreeTermsReader::intersect` is called only by automaton queries — stub the whole surface.

- [ ] Add with minimal `.cpp` body. Commit.

---

## Task 20: Lucene90NormsFormat + Lucene90NormsProducer + NumericDocValues

**Files:**
- `cpp-common/lucene/index/NumericDocValues.{hpp,cpp}`  (abstract)
- `cpp-common/lucene/codecs/lucene90/Lucene90NormsFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/Lucene90NormsProducer.{hpp,cpp}`

**Reference Java:** `upstream/.../index/NumericDocValues.java`, `codecs/lucene90/Lucene90NormsFormat.java`, `Lucene90NormsProducer.java`.

NormsProducer opens `.nvd` (data) + `.nvm` (metadata). Per field: metadata says whether norms are constant (one byte), sparse (gap-encoded), or dense (DirectReader-packed). `getNorms(FieldInfo)` returns a `NumericDocValues` backed by the appropriate reader.

`NumericDocValues` extends `DocIdSetIterator` — has `longValue()` returning the norm value for the current doc.

- [ ] Test: open a fixture norms file, iterate all docs, verify values match expected.

---

## Task 21: LZ4 decompressor

**Files:**
- `cpp-common/lucene/codecs/lucene90/compressing/LZ4.{hpp,cpp}`
- `cpp-common/lucene/test_lz4_decompress_main.cpp`

**Reference Java:** `upstream/.../codecs/compressing/LZ4.java`.

LZ4 is self-contained — port the decoder directly (no system lz4 lib; Lucene has its own implementation). Methods: `decompress(DataInput, int decompressedLen, byte[] dest, int dOff)`. About 150 lines.

- [ ] Test: feed known LZ4-compressed input, verify output. Use `LZ4.compress` in Java (or the `lz4` CLI) to produce a test fixture; read it in cpp and assert. (Or hand-craft a tiny example from the LZ4 format spec.)

---

## Task 22: DeflateDecompressor

**Files:**
- `cpp-common/lucene/codecs/lucene90/compressing/DeflateDecompressor.{hpp,cpp}`
- `cpp-common/lucene/test_deflate_decompress_main.cpp`

**Reference Java:** `upstream/.../codecs/lucene90/DeflateWithPresetDictCompressionMode.java`.

Lucene's "high compression" mode uses zlib Deflate. Implement via zlib `inflate()` — a thin wrapper reading a VInt-length-prefixed deflate stream and decompressing.

- [ ] Test: round-trip a known deflate stream.

---

## Task 23: CompressingStoredFieldsFormat + Reader

**Files:**
- `cpp-common/lucene/codecs/lucene90/compressing/CompressingStoredFieldsFormat.{hpp,cpp}`
- `cpp-common/lucene/codecs/lucene90/compressing/CompressingStoredFieldsReader.{hpp,cpp}`

**Reference Java:** `upstream/.../codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.java`, `Lucene90CompressingStoredFieldsReader.java`.

Reads `.fdt` (data), `.fdx` (index), `.fdm` (metadata) files. Chunk-framed: each chunk holds up to N docs, compressed via LZ4 or Deflate. Reader's `visitDocument(docID, visitor)` seeks to the chunk containing that docID (via .fdx), decompresses, and walks the stored fields yielding them through the visitor.

**Risk from design spec §9.5:** dirty-chunks/sticky-chunks optimization is intricate. Follow the Java source exactly.

- [ ] ~800 lines combined. Deferred test to Task 24.

---

## Task 24: Fixture infrastructure + Phase 2 integration test

**Files:**
- `cpp-common/lucene/test_fixtures/FixtureBuilder.java` — Java program that, given an output directory, writes a hand-crafted Lucene 9.7.0 index with fixed content.
- `cpp-common/lucene/test_fixtures/DumpAll.java` — opens an index, dumps every field, term, posting, stored field, and norm value to a canonical text format.
- `cpp-common/lucene/test_fixtures/tiny_index/` — output of FixtureBuilder for the 3-doc / 2-field case (committed).
- `cpp-common/lucene/test_fixtures/tiny_index.expected.txt` — output of DumpAll on tiny_index (committed).
- `cpp-common/lucene/test_fixtures/multi_segment/` + `.expected.txt`
- `cpp-common/lucene/test_fixtures/shakespeare_small/` + `.expected.txt`
- `cpp-common/lucene/test_fixtures/README.md` — how to regenerate fixtures via `make phase2-fixtures`
- `cpp-common/lucene/test_phase2_fixture_walk_main.cpp` — cpp reader walks each fixture, writes same canonical dump to stdout, test harness diffs against `.expected.txt`.

**Java program structure:**

`FixtureBuilder.java`:
```java
// Usage: java FixtureBuilder <out-dir>
// Writes a deterministic Lucene 9.7.0 index.
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.store.*;

public class FixtureBuilder {
  public static void main(String[] args) throws Exception {
    Path out = Paths.get(args[0]);
    Directory dir = new NIOFSDirectory(out);
    IndexWriterConfig cfg = new IndexWriterConfig(new StandardAnalyzer());
    cfg.setMergePolicy(NoMergePolicy.INSTANCE);
    cfg.setUseCompoundFile(false);
    IndexWriter w = new IndexWriter(dir, cfg);
    // 3 fixed docs
    Document d1 = new Document();
    d1.add(new TextField("contents", "the quick brown fox", Field.Store.YES));
    d1.add(new StringField("path", "doc1", Field.Store.YES));
    w.addDocument(d1);
    // ... d2, d3
    w.commit();
    w.close();
  }
}
```

`DumpAll.java`: opens Directory, iterates every field via `LeafReader::terms(field).iterator()`, dumps `field\tterm\tdocID\tfreq\tpositions` and `field\tdocID\tvalue` for stored fields and `field\tdocID\tnormValue` for norms. Fixed line format; one canonical encoding.

- [ ] Step 1: Write FixtureBuilder.java (and build.xml or Makefile rule for compilation against Lucene 9.7.0 jars).
- [ ] Step 2: Write DumpAll.java.
- [ ] Step 3: Makefile target `phase2-fixtures` that compiles both Java programs (against `benchmarks/dacapo-23.11-MR2-chopin.jar` which contains a bundled Lucene or against a fresh Lucene 9.7.0 download — pick whichever is simpler) and runs them for each scale variant.
- [ ] Step 4: Run `make phase2-fixtures` locally. Commit the generated index directories + `.expected.txt` files. Each index is <1 MB; total commit well under 10 MB.
- [ ] Step 5: Write `test_phase2_fixture_walk_main.cpp` that:
  ```cpp
  int main(int argc, char** argv) {
    // usage: test_phase2_fixture_walk_main <fixture-dir>
    auto dir = std::make_shared<NIOFSDirectory>(argv[1]);
    auto codec = std::make_shared<Lucene90Codec>();
    auto si_fmt = codec->segmentInfoFormat();
    // ... walk + dump to stdout in canonical format
  }
  ```
  The harness is a Python/Shell wrapper around the binary that diffs its stdout against `.expected.txt`.
- [ ] Step 6: `pytest cpp-common/lucene/test_fixtures/test_phase2_fixture_walk.py` runs three cases (one per fixture) asserting diff-clean.
- [ ] Step 7: Commit.

**Budget:** 1 full session for the Java utilities + 1 session for the cpp walk + harness.

---

## Task 25: Phase 2 exit validation

**Files:**
- Modify top-level `Makefile` — add `test-cpp-lucene-phase2` target.
- Create `cpp-common/lucene/PHASE2_EXIT.md`.

- [ ] **Step 1:** Add Makefile target that runs all 15 Phase 2 test binaries + the pytest fixture walk.

```makefile
.PHONY: test-cpp-lucene-phase2
test-cpp-lucene-phase2:
	@echo "Running cpp-common/lucene Phase 2 read-codec tests..."
	cd benchmarks/build && cmake .. && $(MAKE) -j4 \
	  cpp_common_lucene_test_codec_util \
	  cpp_common_lucene_test_field_infos \
	  cpp_common_lucene_test_field_infos_format \
	  cpp_common_lucene_test_segment_infos_read \
	  cpp_common_lucene_test_fst_read \
	  cpp_common_lucene_test_fst_enum \
	  cpp_common_lucene_test_for_util \
	  cpp_common_lucene_test_pfor_util \
	  cpp_common_lucene_test_skip_reader \
	  cpp_common_lucene_test_norms_producer \
	  cpp_common_lucene_test_lz4_decompress \
	  cpp_common_lucene_test_deflate_decompress \
	  cpp_common_lucene_test_compound_read \
	  cpp_common_lucene_test_phase2_fixture_walk
	cd benchmarks/build && ctest --output-on-failure -R '^cpp_common_lucene_(codec_util|field_infos|field_infos_format|segment_infos_read|fst_read|fst_enum|for_util|pfor_util|skip_reader|norms_producer|lz4_decompress|deflate_decompress|compound_read|phase2_fixture_walk)$$'
	$(PYTHON) -m pytest benchmarks/cpp-common/lucene/test_fixtures/test_phase2_fixture_walk.py -v
```

- [ ] **Step 2:** Verify `make test-cpp-lucene-phase2` runs green.
- [ ] **Step 3:** Verify `make test-cpp-lucene` (Phase 1 umbrella) still runs green — no regression.
- [ ] **Step 4:** Write `cpp-common/lucene/PHASE2_EXIT.md` summarizing delivered scope, known follow-ups (especially any Phase 1 TODOs now addressed — e.g., Murmur3 hash, VInt length prefix in BytesRefHash), and the Phase 3 starting point.
- [ ] **Step 5:** Commit.

---

## Phase 2 completion checklist

Before declaring Phase 2 done, confirm:

- [ ] All 14 Phase 2 unit test binaries pass.
- [ ] `test_phase2_fixture_walk` produces byte-identical canonical dumps on all three fixtures against `DumpAll.java`'s output.
- [ ] `make test-cpp-lucene` (Phase 1) still green — no regression.
- [ ] Any Phase 1 deferred items needed by Phase 2 were upgraded in-line (e.g., if BytesRefHash's hash function was needed byte-parity, the Murmur3 port was done inside the first task that required it).

If all pass: Phase 2 is done. Invoke `/superpowers:writing-plans` to produce the Phase 3 plan (cpp-lusearch retrofit to Lucene-native reads + the four-way gate for Java-index ↔ cpp-lusearch round-trip).

---

## Notes for executors

- Each task has ~5-10 implementation steps. Time budget: Phase 2 as a whole is ~4 sessions; individual tasks range from 10 minutes (abstracts) to 1 full session (FST, Lucene90PostingsReader, BlockTreeTermsReader, fixture infrastructure).
- **Clangd diagnostic warnings are mostly LSP-config artifacts** (C++17-extensions, unused-includes) — safe to ignore unless the actual build fails.
- **Narrowing errors on test literals:** wrap with `static_cast<int32_t>(...)` etc. as Phase 1 did.
- **When an upstream Java method uses features not yet ported** (e.g., `CloseableThreadLocal`, `DocValuesFormat` beyond norms), stub it with `throw UnsupportedOperationException("not in Phase 2")` and add a `// TODO(Phase 3+):` comment. Don't block on out-of-scope classes.
- **Do not re-port classes** that already exist in cpp-lusearch (e.g., `Term`, `BytesRef`, `Fields`, some PostingsEnum abstracts). Grep first; extend if needed.
- **FST and Lucene90PostingsReader are the hardest** — budget slack for debugging. The fixture-walk test in Task 24 is your oracle — if the cpp dump diverges from Java's, compare byte-by-byte against the vendored Java source.
