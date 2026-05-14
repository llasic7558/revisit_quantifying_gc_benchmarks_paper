# cpp-luindex Phase 4 — Write-side Codec90 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Port Lucene 9.7.0's write-side codec90 to C++17 so cpp code can produce a Lucene-format index that the Phase 2 read-side stack can open and that Java `DirectoryReader.open()` can also open.

**Architecture:** Class-by-class transliteration mirroring Phase 2 (A3 fidelity rules from design spec §4). Each Java writer → C++ class held via `shared_ptr` with virtual dispatch. Round-trip validation: cpp writers produce a tiny fixture, cpp Phase 2 readers consume it; same fixture also opens via Java `DirectoryReader`. Single-threaded indexing — no `DocumentsWriter` thread machinery (that's Phase 5).

**Tech Stack:** C++17, CMake 3.16+, zlib (already linked Phase 1), Phase 1+2+3 static libs (`cpp_common_lucene_*`).

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.4 Phase 4, §9 risks
- Phase 2 exit: `cpp-common/lucene/PHASE2_EXIT.md`
- Phase 3 exit: `cpp-lusearch/PHASE3_EXIT.md` (gate deferred)
- Vendored Lucene: `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/`
  - `util/fst/FSTCompiler.java` (817 lines), `util/fst/NodeHash.java` (191)
  - `codecs/PostingsWriterBase.java` (77), `codecs/PushPostingsWriterBase.java` (195), `codecs/FieldsConsumer.java` (101)
  - `codecs/lucene90/Lucene90PostingsWriter.java` (536), `Lucene90SkipWriter.java` (237)
  - `codecs/lucene90/blocktree/Lucene90BlockTreeTermsWriter.java` (1197)
  - `codecs/StoredFieldsWriter.java` (234), `codecs/NormsConsumer.java` (184)
  - `codecs/lucene90/Lucene90NormsConsumer.java` (176)
  - `codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.java` (719), `FieldsIndexWriter.java` (203)
  - `codecs/compressing/LZ4.java` (extend existing port with compress half)

**Fidelity rules** (carried over from Phase 1/2/3):
1. Java class → C++ class held via `shared_ptr`. Virtual dispatch on abstracts.
2. Each class in own `.hpp/.cpp` pair under namespace mirroring Java package.
3. Per-class STATIC library convention: `cpp_common_lucene_<snake>`.
4. `int64_t` everywhere Java has `long`. Never C++ `long`.
5. `lucene::IOException` / `CorruptIndexException` etc. propagate as exceptions.
6. Forward decl over full include in headers.
7. Ignore clangd C++17-extensions / unused-includes / std::optional / std::filesystem warnings (LSP artifact; build is C++17).
8. Wrap narrowing literals with `static_cast<int32_t>(...)` if `-Wnarrowing` fires.

---

## File structure after this plan

**Created in `cpp-common/lucene/util/fst/`:**
- `NodeHash.{hpp,cpp}` — suffix-sharing minimization for FST nodes
- `FSTCompiler.{hpp,cpp}` — incremental FST builder

**Modified in `cpp-common/lucene/util/fst/`:**
- `BytesStore.{hpp,cpp}` — extend with full write API (Phase 2 had partial)

**Created in `cpp-common/lucene/codecs/`:**
- `PostingsWriterBase.{hpp,cpp}` (abstract)
- `PushPostingsWriterBase.{hpp,cpp}` (abstract intermediate; mirrors PostingsReaderBase relation to Lucene90PostingsReader)
- `FieldsConsumer.{hpp,cpp}` (abstract — write counterpart of FieldsProducer)
- `StoredFieldsWriter.{hpp,cpp}` (abstract)
- `NormsConsumer.{hpp,cpp}` (abstract)

**Created in `cpp-common/lucene/codecs/lucene90/`:**
- `Lucene90PostingsWriter.{hpp,cpp}` — `.doc/.pos/.pay` writer
- `Lucene90SkipWriter.{hpp,cpp}`
- `Lucene90NormsConsumer.{hpp,cpp}` — `.nvd/.nvm` writer

**Created in `cpp-common/lucene/codecs/blocktree/`:**
- `Lucene90BlockTreeTermsWriter.{hpp,cpp}` — `.tim/.tip/.tmd` writer + per-field `TermsWriter` + `PendingTerm`/`PendingBlock`

**Created in `cpp-common/lucene/codecs/lucene90/compressing/`:**
- `Lucene90CompressingStoredFieldsWriter.{hpp,cpp}` — `.fdt/.fdx/.fdm` writer
- `FieldsIndexWriter.{hpp,cpp}` — chunk-offset writer used by stored fields

**Modified in `cpp-common/lucene/codecs/lucene90/compressing/`:**
- `LZ4.{hpp,cpp}` — extend with `compress()` half (decompress already from Phase 2 Task 21)

**Modified in `cpp-common/lucene/codecs/lucene90/`:**
- `Lucene90SegmentInfoFormat.{hpp,cpp}` — add `write()` (was stubbed in Phase 2 Task 5)
- (Existing Lucene94FieldInfosFormat handles read; for write, port Lucene90FieldInfosFormat write half OR add Lucene94 write half — see Task 14)
- `Lucene90CompoundFormat.{hpp,cpp}` — add `write()` (Phase 2 Task 7 wrote a quick implementation; verify completeness)

**Created tests:**
- `test_fst_write_main.cpp` — round-trip FST build → serialize → Phase 2 read
- `test_postings_writer_main.cpp` — write `.doc/.pos/.pay` block then read with Phase 2
- `test_blocktree_terms_writer_main.cpp` — single-field tiny terms write+read round-trip
- `test_stored_fields_writer_main.cpp`
- `test_norms_consumer_main.cpp`
- `test_lz4_compress_main.cpp` — round-trip LZ4 via cpp compress + cpp decompress
- `test_phase4_round_trip_main.cpp` — full integration: cpp writers build a 5-doc fixture; cpp readers (Phase 2) walk every term/posting/stored field/norm; assert values match the input

---

## Exit criterion (per design spec §6.4)

Phase 4 is done when all four hold:

1. **Phase 1+2+3 unit tests still pass** — `make test-cpp-lucene` (12), `make test-cpp-lucene-phase2` (21+2 fixture walks), Phase 3 unit tests (54 total ctest with `^cpp_(common_lucene|lusearch)_`).
2. **All new Phase 4 unit tests pass** — every new test binary green via `make test-cpp-lucene-phase4` (new umbrella).
3. **Round-trip test green** — `cpp_common_lucene_test_phase4_round_trip` builds an index via cpp writers, opens it via cpp Phase 2 readers, asserts every term/posting/stored field/norm matches the input.
4. **Java cross-validation** — same cpp-built index opens cleanly via Java `DirectoryReader.open()`. A tiny Java program `OpenAndCount.java` opens it, prints `numDocs` + per-field term counts. Output matches a hand-computed expected.

---

## Task 1: BytesStore write API completion

**Files:**
- Modify: `cpp-common/lucene/util/fst/BytesStore.{hpp,cpp}` — verify the write-side API (Phase 2 Task 8 noted "write API was included since it's needed for FST construction anyway")
- Test: `cpp-common/lucene/test_bytes_store_write_main.cpp` (new)

**Reference Java:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/fst/BytesStore.java`

Phase 2 Task 8 implemented BytesStore with both read and write halves. Verify completeness; the FST builder (Task 3) will exercise it.

- [ ] **Step 1: Verify API surface**

```bash
grep -n "void writeByte\|void writeBytes\|void writeInt\|void truncate\|reverse\|finish\|writeTo\|getPosition\|copyBytes" cpp-common/lucene/util/fst/BytesStore.hpp
```

Expected methods (from Java): `writeByte(byte)`, `writeBytes(uint8_t*, int)`, `writeByte(int pos, byte)`, `writeBytes(int pos, uint8_t*, int)`, `writeInt(int pos, int)`, `reverse(int srcPos, int destPos)`, `skipBytes(int)`, `truncate(int newLen)`, `finish()`, `writeTo(DataOutput)`, `copyBytes(DataInput, int len)`.

- [ ] **Step 2: Write a focused round-trip test** (`test_bytes_store_write_main.cpp`):

```cpp
#include "util/fst/BytesStore.hpp"
#include <cassert>
#include <cstdio>
int main() {
  using namespace lucene::util::fst;
  BytesStore bs(/*blockBits=*/3);  // 8-byte blocks to force multi-block
  for (int i = 0; i < 100; ++i) bs.writeByte(static_cast<uint8_t>(i & 0xff));
  bs.finish();
  assert(bs.getPosition() == 100);
  // Read back via forward reader
  auto rd = bs.getForwardReader();
  for (int i = 0; i < 100; ++i) {
    uint8_t b = rd->readByte();
    assert(b == (i & 0xff));
  }
  // Reverse a sub-range and verify
  bs.reverse(10, 20);  // reverses bytes between positions 10 and 20 inclusive
  // ... assertion per Java behavior
  std::printf("test_bytes_store_write_main: passed\n");
  return 0;
}
```

If `BytesStore` doesn't expose all needed methods, add them now. Use Java as the spec.

- [ ] **Step 3: Append to CMakeLists.txt**

```cmake
add_executable(cpp_common_lucene_test_bytes_store_write test_bytes_store_write_main.cpp)
target_link_libraries(cpp_common_lucene_test_bytes_store_write PRIVATE cpp_common_lucene_bytes_store)
add_test(NAME cpp_common_lucene_bytes_store_write COMMAND cpp_common_lucene_test_bytes_store_write)
set_tests_properties(cpp_common_lucene_bytes_store_write PROPERTIES LABELS "unit")
```

- [ ] **Step 4: Build + run**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 cpp_common_lucene_test_bytes_store_write
ctest -R '^cpp_common_lucene_bytes_store_write$' --output-on-failure
```

- [ ] **Step 5: Commit**

```bash
git add cpp-common/lucene/util/fst/BytesStore.hpp cpp-common/lucene/util/fst/BytesStore.cpp \
        cpp-common/lucene/test_bytes_store_write_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util/fst: BytesStore write API verification + test (Phase 4 Task 1)"
```

---

## Task 2: NodeHash (suffix-sharing minimization)

**Files:**
- Create: `cpp-common/lucene/util/fst/NodeHash.{hpp,cpp}`
- Test: `cpp-common/lucene/test_fst_node_hash_main.cpp`

**Reference Java:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/fst/NodeHash.java` (191 lines).

NodeHash deduplicates FST nodes during construction — required for FST minimization. It's a hash table keyed on node contents (arc list) with linear probing. Handles two collision cases per Java.

Public API:
- `NodeHash(FST fst, FSTCompiler.UnCompiledNode node, FST.BytesReader bytesReader)` — verify exact signature in Java.
- `add(FSTCompiler.UnCompiledNode<T>) → long` — returns the canonical node address (re-use existing or assign new).

Internal: `count_`, `mask_`, `table_` (hash table of long node addresses), `hash(node) → long`, `nodesEqual(node, address) → bool`.

- [ ] **Step 1: Read NodeHash.java in full**

```bash
cat cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/fst/NodeHash.java
```

- [ ] **Step 2: Write `NodeHash.hpp`**

Skeleton:
```cpp
#pragma once
#include "util/fst/FST.hpp"
#include <memory>
#include <vector>
namespace lucene::util::fst {
class FSTCompiler;  // forward — defined in Task 3
class NodeHash {
 public:
  NodeHash(std::shared_ptr<FST> fst, std::shared_ptr<FST::BytesReader> in);
  int64_t add(FSTCompiler& compiler, /*UnCompiledNode*/ void* nodeIn);
  size_t count() const { return count_; }
 private:
  int64_t hash(/*UnCompiledNode*/ void* node) const;
  int64_t hash(int64_t node) const;
  bool nodesEqual(/*UnCompiledNode*/ void* node, int64_t address) const;
  void rehash();
  std::shared_ptr<FST> fst_;
  std::shared_ptr<FST::BytesReader> in_;
  std::vector<int64_t> table_;
  int64_t mask_;
  int64_t count_ = 0;
};
}
```

The `void*` for UnCompiledNode is a forward-declared placeholder — replace with the real type once Task 3 defines `FSTCompiler::UnCompiledNode`. **Order of operations:** Implement Task 3's `UnCompiledNode` definition first as a struct in `FSTCompiler.hpp`, then come back here.

- [ ] **Step 3: Write `NodeHash.cpp`** — direct port from Java. Hash function uses FNV-style (read Java source for exact mixer).

- [ ] **Step 4: Test** — construct a small FST, add a few duplicate suffix nodes, verify NodeHash returns the same address for them.

- [ ] **Step 5: CMake + build + commit**

```cmake
add_library(cpp_common_lucene_fst_node_hash STATIC util/fst/NodeHash.cpp)
target_include_directories(cpp_common_lucene_fst_node_hash PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst_node_hash PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst_node_hash PUBLIC cpp_common_lucene_fst)
```

```bash
git commit -m "cpp-common/lucene/util/fst: NodeHash suffix-sharing (Phase 4 Task 2)"
```

---

## Task 3: FSTCompiler (FST builder)

**Files:**
- Create: `cpp-common/lucene/util/fst/FSTCompiler.{hpp,cpp}`
- Test: `cpp-common/lucene/test_fst_compiler_main.cpp`

**Reference Java:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/fst/FSTCompiler.java` (817 lines). **Largest single class in Phase 4 — budget 1 full session.**

FSTCompiler / Builder is the incremental FST construction algorithm. Inputs are added in lexicographically-sorted order; each added input may freeze tail nodes of the previously-added input. Uses NodeHash (Task 2) for suffix sharing.

Inner classes (Java):
- `UnCompiledNode<T>` — node still being built; holds arcs, output, isFinal
- `Arc<T>` — pending arc (label, target, output, etc.)
- `CompiledNode` — node after freezing (just has the FST address)

Public API:
- `FSTCompiler::Builder(...).build() → FSTCompiler` (Builder pattern)
- ctor params: `FST.INPUT_TYPE`, `Outputs<T>`, `int minSuffixCount1`, `int minSuffixCount2`, `bool doShareSuffix`, `bool doShareNonSingletonNodes`, `int shareMaxTailLength`, `bool allowFixedLengthArcs`, `int bytesPageBits`, `float directAddressingMaxOversizingFactor`
- `add(IntsRef input, T output)` — add one input/output pair (input MUST be lexicographically > last added)
- `compile() → FST<T>` — finalize and return the immutable FST

Phase 2's `FST` (read-only) needs to expand: add a `pack()` / `finish()` method that takes the compiler's `BytesStore` and turns the FST mutable bytes into the canonical immutable form.

**Strategy:** Read FSTCompiler.java in full first. Port methodically. The state machine for `freezeTail` + `add` is the hard part.

- [ ] **Step 1: Read Java**

```bash
cat cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/fst/FSTCompiler.java | head -200
```

- [ ] **Step 2: Define inner types** in `FSTCompiler.hpp` — `UnCompiledNode`, `Arc<T>`. T is `BytesRef` (Outputs<BytesRef>).

- [ ] **Step 3: Implement `add(IntsRef, BytesRef)`** — this is `freezeTail` + new `UnCompiledNode` chain.

- [ ] **Step 4: Implement `compile()`** — freezes everything, returns FST.

- [ ] **Step 5: Implement `compileNode(UnCompiledNode, int tailLength)`** — uses NodeHash (Task 2).

- [ ] **Step 6: Test — round-trip**

```cpp
// Build an FST with terms ["abc"->1, "abd"->2, "xyz"->3]
auto outputs = lucene::util::fst::ByteSequenceOutputs::getSingleton();
lucene::util::fst::FSTCompiler::Builder b(FST::INPUT_TYPE::BYTE1, outputs);
auto compiler = b.build();
compiler.add(toIntsRef("abc"), toBytesRef(1));
compiler.add(toIntsRef("abd"), toBytesRef(2));
compiler.add(toIntsRef("xyz"), toBytesRef(3));
auto fst = compiler.compile();
// Use Phase 2 BytesRefFSTEnum to walk and verify.
auto e = lucene::util::fst::BytesRefFSTEnum(fst);
assert(e.next() != nullptr);
// ... etc
```

- [ ] **Step 7: CMake + commit**

```cmake
add_library(cpp_common_lucene_fst_compiler STATIC util/fst/FSTCompiler.cpp)
target_link_libraries(cpp_common_lucene_fst_compiler PUBLIC
    cpp_common_lucene_fst cpp_common_lucene_fst_node_hash cpp_common_lucene_fst_outputs)
```

```bash
git commit -m "cpp-common/lucene/util/fst: FSTCompiler incremental builder (Phase 4 Task 3)"
```

**Risk:** FST builder is the single most error-prone Phase 4 component. Off-by-one in `freezeTail` corrupts every term lookup. Test against multiple input shapes (sorted alphabetic, single-char, long-prefix-sharing) before declaring done.

---

## Task 4: PostingsWriterBase + PushPostingsWriterBase abstracts

**Files:**
- Create: `cpp-common/lucene/codecs/PostingsWriterBase.{hpp,cpp}` (77 lines Java, abstract)
- Create: `cpp-common/lucene/codecs/PushPostingsWriterBase.{hpp,cpp}` (195 lines Java, abstract intermediate)

**Reference Java:** `codecs/PostingsWriterBase.java`, `codecs/PushPostingsWriterBase.java`.

`PostingsWriterBase` mirrors `PostingsReaderBase` (Phase 2 Task 14). `PushPostingsWriterBase` is an abstract intermediate that drives `Lucene90PostingsWriter` via a push-style API: `startTerm`, `startDoc`, `addPosition`, `finishDoc`, `finishTerm`. The terms writer (Task 8) calls these in sequence.

Public API on `PushPostingsWriterBase`:
- `init(IndexOutput, SegmentWriteState)`
- `setField(FieldInfo) → int` (returns longSize for the term encoding)
- `startTerm(NumericDocValues norms)` — note norms reference; for Phase 4 norms is null OK
- `startDoc(int docID, int termDocFreq)`
- `addPosition(int position, BytesRef payload, int startOffset, int endOffset)`
- `finishDoc()`
- `finishTerm(BlockTermState state)`
- `encodeTerm(DataOutput, FieldInfo, BlockTermState, bool absolute)`
- `close()`

`SegmentWriteState` — counterpart to `SegmentReadState` (Phase 2 Task 2). Header-only POD struct.

- [ ] **Step 1: Read both Java files**

- [ ] **Step 2: Write the headers** — match Java pure-virtual surface. Vtable anchor in `.cpp`.

- [ ] **Step 3: Write `cpp-common/lucene/codecs/SegmentWriteState.hpp`** — POD struct mirroring `SegmentReadState`.

- [ ] **Step 4: CMake + commit** — per-class STATIC libs, no test (all abstract). Build verifies compile.

```cmake
add_library(cpp_common_lucene_postings_writer_base STATIC codecs/PostingsWriterBase.cpp)
add_library(cpp_common_lucene_push_postings_writer_base STATIC codecs/PushPostingsWriterBase.cpp)
target_link_libraries(cpp_common_lucene_push_postings_writer_base PUBLIC cpp_common_lucene_postings_writer_base)
```

```bash
git commit -m "cpp-common/lucene/codecs: PostingsWriterBase + PushPostingsWriterBase abstracts (Phase 4 Task 4)"
```

---

## Task 5: Lucene90SkipWriter

**Files:**
- Create: `cpp-common/lucene/codecs/lucene90/Lucene90SkipWriter.{hpp,cpp}` (237 lines Java)
- Test: `cpp-common/lucene/test_skip_writer_main.cpp`

**Reference Java:** `Lucene90SkipWriter.java`.

Mirrors the skip reader (Phase 2 Task 13). Multi-level skip data: every BLOCK_SIZE docs the writer records a skip entry; every SKIP_INTERVAL skip entries on level N produce a level-(N+1) entry.

Public API:
- ctor `(int maxSkipLevels, int blockSize, int docCount, IndexOutput docOut, IndexOutput posOut, IndexOutput payOut)`
- `setField(bool fieldHasPositions, bool fieldHasOffsets, bool fieldHasPayloads)`
- `resetSkip()`
- `bufferSkip(int doc, int numDocs, long docFP, long posFP, int posBufferUpto, int payloadByteUpto, long payFP)`
- `writeSkip(IndexOutput) → long` (returns the skip offset)

- [ ] **Step 1-7: standard pattern.** Test: round-trip via Phase 2 `Lucene90SkipReader`.

```bash
git commit -m "cpp-common/lucene/codecs/lucene90: Lucene90SkipWriter (Phase 4 Task 5)"
```

---

## Task 6: Lucene90PostingsWriter

**Files:**
- Create: `cpp-common/lucene/codecs/lucene90/Lucene90PostingsWriter.{hpp,cpp}` (536 lines Java)
- Test: `cpp-common/lucene/test_postings_writer_main.cpp`

**Reference Java:** `Lucene90PostingsWriter.java`.

Concrete `PushPostingsWriterBase` impl. Writes `.doc/.pos/.pay` files. Block-encodes 128 docs at a time via `ForUtil`/`PForUtil` (already ported Phase 2 Tasks 11-12). Manages skip-list emission via `Lucene90SkipWriter` (Task 5).

Inner state per term: doc-deltas buffer, freq buffer, position buffer, payload byte pool, offset buffer. When a 128-doc block fills, `pforUtil.encode()` packs and writes to `.doc`/`.pos`/`.pay`.

Public API: extends PushPostingsWriterBase — `startTerm/startDoc/addPosition/finishDoc/finishTerm`.

Constants from `Lucene90PostingsFormat` (already in Phase 2): `BLOCK_SIZE = 128`, file extensions, codec names, version constants.

- [ ] **Step 1: Read Java** — long file, methodical port.

- [ ] **Step 2: Write `Lucene90PostingsWriter.hpp`**.

- [ ] **Step 3: Implement** — match Java `startTerm`/`startDoc`/`addPosition`/`finishDoc`/`finishTerm` block-encoding logic verbatim.

- [ ] **Step 4: Test — round-trip**

```cpp
// Write postings for a term with [(doc=1,freq=2,pos=[0,1]), (doc=5,freq=1,pos=[3])]
// Read with Phase 2 Lucene90PostingsReader and assert.
```

- [ ] **Step 5: CMake + commit**

```cmake
add_library(cpp_common_lucene_lucene90_postings_writer STATIC
    codecs/lucene90/Lucene90PostingsWriter.cpp)
target_link_libraries(cpp_common_lucene_lucene90_postings_writer PUBLIC
    cpp_common_lucene_push_postings_writer_base
    cpp_common_lucene_lucene90_for_util
    cpp_common_lucene_lucene90_pfor_util
    cpp_common_lucene_lucene90_skip_writer
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info)
```

```bash
git commit -m "cpp-common/lucene/codecs/lucene90: Lucene90PostingsWriter (Phase 4 Task 6)"
```

**Budget: 1 session.** Pairs with Phase 2 Task 14 reader.

---

## Task 7: FieldsConsumer abstract

**Files:**
- Create: `cpp-common/lucene/codecs/FieldsConsumer.{hpp,cpp}` (101 lines Java, abstract)

**Reference Java:** `codecs/FieldsConsumer.java`.

Abstract write-side counterpart to `FieldsProducer` (Phase 2 Task 2). Methods: `write(Fields fields, NormsProducer norms)`, `merge(MergeState mergeState, NormsProducer)`, `close()`.

For Phase 4 we don't need merge — stub it as `throw UnsupportedOperationException("merge not in Phase 4")`. Phase 7+ adds merge.

- [ ] **Step 1-3: write the abstract.** Vtable anchor.

- [ ] **Step 4: CMake + commit**

```cmake
add_library(cpp_common_lucene_fields_consumer STATIC codecs/FieldsConsumer.cpp)
target_link_libraries(cpp_common_lucene_fields_consumer PUBLIC cpp_common_lucene_fields_producer)
```

```bash
git commit -m "cpp-common/lucene/codecs: FieldsConsumer abstract (Phase 4 Task 7)"
```

---

## Task 8: Lucene90BlockTreeTermsWriter

**Files:**
- Create: `cpp-common/lucene/codecs/blocktree/Lucene90BlockTreeTermsWriter.{hpp,cpp}` (1197 lines Java — **largest single class in Phase 4**)
- Test: `cpp-common/lucene/test_blocktree_terms_writer_main.cpp`

**Reference Java:** `codecs/lucene90/blocktree/Lucene90BlockTreeTermsWriter.java`.

Concrete `FieldsConsumer`. Writes `.tim` (terms data), `.tip` (terms index = FST), `.tmd` (terms metadata) per segment. Per-field, builds an FST via `FSTCompiler` (Task 3) keyed on term-prefix-blocks; non-leaf blocks contain pointers to sub-blocks; leaf blocks contain term suffixes + per-term postings metadata via `Lucene90PostingsWriter` (Task 6).

Inner classes (Java):
- `TermsWriter` — per-field state, accumulates terms, flushes blocks.
- `PendingEntry` — base for either pending term or pending block.
- `PendingTerm` — accumulated term + its BlockTermState.
- `PendingBlock` — accumulated block of children, eventually frozen.

Algorithm: blocks form a tree where each internal node spans a prefix. When the per-prefix term count crosses `MIN_BLOCK_SIZE` (= 25), the writer flushes a leaf block; when nested terms grow past `MAX_BLOCK_SIZE` (= 48), it splits via floor blocks.

**Strategy:** Read Java in full. Port `TermsWriter::push`/`finishTerm` for accumulation, `writeBlocks` for flushing, `compileIndex` for building the per-field FST.

- [ ] **Step 1: Read Java** — long, dense.

- [ ] **Step 2: Write skeleton.** Constants from Java: `OUTPUT_FLAGS_NUM_BITS = 2`, `OUTPUT_FLAG_IS_FLOOR = 0x1`, `OUTPUT_FLAG_HAS_TERMS = 0x2`, `MIN_BLOCK_SIZE = 25`, `MAX_BLOCK_SIZE = 48`, codec names, version constants.

- [ ] **Step 3: Implement `TermsWriter`** — `push(BytesRef term, BlockTermState)` adds a term; `finish()` flushes remaining and emits FST.

- [ ] **Step 4: Implement `compileIndex`** — convert pending blocks into FST entries.

- [ ] **Step 5: Test — round-trip**

```cpp
// Build a single-field tiny terms set: ["alpha", "beta", "gamma"], each with a
// minimal BlockTermState (docFreq=1, totalTermFreq=1, no postings actually
// written — just the metadata).
// Open with Phase 2 BlockTreeTermsReader; iterate via SegmentTermsEnum::next();
// assert all three terms appear in order.
```

- [ ] **Step 6: CMake + commit**

```cmake
add_library(cpp_common_lucene_blocktree_terms_writer STATIC
    codecs/blocktree/Lucene90BlockTreeTermsWriter.cpp)
target_link_libraries(cpp_common_lucene_blocktree_terms_writer PUBLIC
    cpp_common_lucene_fields_consumer
    cpp_common_lucene_fst_compiler
    cpp_common_lucene_fst_outputs
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_blocktree_stats
    cpp_common_lucene_postings_writer_base
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info)
```

```bash
git commit -m "cpp-common/lucene/codecs/blocktree: Lucene90BlockTreeTermsWriter (Phase 4 Task 8)"
```

**Budget: 1 full session.**

---

## Task 9: StoredFieldsWriter abstract + LZ4 compress half

**Files:**
- Create: `cpp-common/lucene/codecs/StoredFieldsWriter.{hpp,cpp}` (234 lines Java, abstract)
- Modify: `cpp-common/lucene/codecs/lucene90/compressing/LZ4.{hpp,cpp}` — add `compress` half (~150 Java lines)
- Test: `cpp-common/lucene/test_lz4_compress_main.cpp` — round-trip via cpp compress + cpp decompress.

**Reference Java:** `codecs/StoredFieldsWriter.java`, `codecs/compressing/LZ4.java`.

`StoredFieldsWriter` is abstract — counterpart to `StoredFieldsReader` (Phase 2 Task 2). Methods: `startDocument()`, `finishDocument()`, `writeField(FieldInfo, IndexableField)`, `merge(MergeState)` (defer), `finish(FieldInfos, int numDocs)`, `close()`.

`LZ4` already has `decompress` from Phase 2 Task 21. Add `compress(in, srcLen, out)` and `compressWithDictionary(...)`. Read Java carefully — the LZ4 fast/high mode selection lives in the compressor.

- [ ] **Step 1: Write StoredFieldsWriter abstract.**

- [ ] **Step 2: Port LZ4::compress** — direct byte-for-byte port.

- [ ] **Step 3: Test** — round-trip a 1KB random buffer through compress+decompress.

- [ ] **Step 4: CMake + commit**

```cmake
add_library(cpp_common_lucene_stored_fields_writer STATIC codecs/StoredFieldsWriter.cpp)
target_link_libraries(cpp_common_lucene_stored_fields_writer PUBLIC cpp_common_lucene_stored_fields_reader)
# LZ4 already built; just extend the .cpp.
```

```bash
git commit -m "cpp-common/lucene/codecs: StoredFieldsWriter abstract + LZ4::compress (Phase 4 Task 9)"
```

---

## Task 10: FieldsIndexWriter

**Files:**
- Create: `cpp-common/lucene/codecs/lucene90/compressing/FieldsIndexWriter.{hpp,cpp}` (203 lines Java)

**Reference Java:** `codecs/lucene90/compressing/FieldsIndexWriter.java`.

Writes the `.fdx` chunk-offset index used by `CompressingStoredFieldsWriter` (Task 11). Counterpart to `FieldsIndexReader` (Phase 2 Task 23).

- [ ] **Steps 1-7 standard pattern.** Test: round-trip a set of (docID → fileOffset) entries via FieldsIndexWriter then `FieldsIndexReader::lookup`.

```cmake
add_library(cpp_common_lucene_fields_index_writer STATIC
    codecs/lucene90/compressing/FieldsIndexWriter.cpp)
target_link_libraries(cpp_common_lucene_fields_index_writer PUBLIC
    cpp_common_lucene_direct_packed cpp_common_lucene_codec_util)
```

```bash
git commit -m "cpp-common/lucene/codecs/lucene90/compressing: FieldsIndexWriter (Phase 4 Task 10)"
```

---

## Task 11: Lucene90CompressingStoredFieldsWriter

**Files:**
- Create: `cpp-common/lucene/codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.{hpp,cpp}` (719 lines Java)
- Test: `cpp-common/lucene/test_stored_fields_writer_main.cpp`

**Reference Java:** `codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.java`.

Concrete `StoredFieldsWriter`. Chunk-frames per-doc stored fields into `.fdt` (compressed via LZ4 from Task 9), records chunk offsets in `.fdx` (via Task 10's FieldsIndexWriter), and meta in `.fdm`.

Per the design spec §9.5: dirty-chunks/sticky-chunks logic is intricate — match Java exactly.

- [ ] **Step 1-7 standard pattern.** Test: write 5 docs with `path` + `contents` stored, read via Phase 2's `Lucene90CompressingStoredFieldsReader::visitDocument`.

```cmake
add_library(cpp_common_lucene_compressing_stored_fields_writer STATIC
    codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.cpp)
target_link_libraries(cpp_common_lucene_compressing_stored_fields_writer PUBLIC
    cpp_common_lucene_stored_fields_writer
    cpp_common_lucene_fields_index_writer
    cpp_common_lucene_lz4
    cpp_common_lucene_deflate_decompressor   # symmetric: also need DeflateCompressor in this task
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info)
```

```bash
git commit -m "cpp-common/lucene/codecs/lucene90/compressing: Lucene90CompressingStoredFieldsWriter (Phase 4 Task 11)"
```

**Note:** Task 11 may need a `DeflateCompressor` companion if HIGH_COMPRESSION mode is exercised in tests. Phase 2 only ported `DeflateDecompressor`. The simplest path: stick with LZ4 (BEST_SPEED) for Phase 4 tests; defer DeflateCompressor to Phase 5+ if/when needed.

---

## Task 12: NormsConsumer + Lucene90NormsConsumer

**Files:**
- Create: `cpp-common/lucene/codecs/NormsConsumer.{hpp,cpp}` (184 lines Java, abstract)
- Create: `cpp-common/lucene/codecs/lucene90/Lucene90NormsConsumer.{hpp,cpp}` (176 lines Java, concrete)
- Test: `cpp-common/lucene/test_norms_consumer_main.cpp`

**Reference Java:** `codecs/NormsConsumer.java`, `codecs/lucene90/Lucene90NormsConsumer.java`.

`NormsConsumer` mirrors `NormsProducer` (Phase 2 Task 20). `Lucene90NormsConsumer` writes `.nvd` (data) + `.nvm` (metadata).

For Phase 4, focus on the **dense norms path** (constant + 1/2/4/8-byte fixed-width) — same restriction as Phase 2 (sparse uses `IndexedDISI` which is still stub).

- [ ] **Step 1-7:** Test — write norms for a 100-doc field with random byte values, read via Phase 2's `Lucene90NormsProducer::getNorms`, verify each doc's norm round-trips.

```cmake
add_library(cpp_common_lucene_norms_consumer STATIC codecs/NormsConsumer.cpp)
add_library(cpp_common_lucene_lucene90_norms_consumer STATIC
    codecs/lucene90/Lucene90NormsConsumer.cpp)
target_link_libraries(cpp_common_lucene_lucene90_norms_consumer PUBLIC
    cpp_common_lucene_norms_consumer
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_direct_packed
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info)
```

```bash
git commit -m "cpp-common/lucene/codecs/lucene90: NormsConsumer + Lucene90NormsConsumer (Phase 4 Task 12)"
```

---

## Task 13: Segment-info / field-infos / compound writer halves

**Files:**
- Modify: `cpp-common/lucene/codecs/lucene90/Lucene90SegmentInfoFormat.{hpp,cpp}` — add `write(SegmentInfo, Directory, IOContext)`. Phase 2 Task 5 may have already added a partial version (a writer was needed for the round-trip test in Task 5); verify completeness.
- Modify: `cpp-common/lucene/codecs/lucene94/Lucene94FieldInfosFormat.{hpp,cpp}` (or add a Lucene90 version) — add `write(FieldInfos, Directory, SegmentInfo, segmentSuffix, IOContext)`.
- Modify: `cpp-common/lucene/codecs/lucene90/Lucene90CompoundFormat.{hpp,cpp}` — add `write(Directory, SegmentInfo, IOContext)`. Phase 2 Task 7 wrote a quick `write` already; verify against Java spec.

**Reference Java:** Same files already used for read side in Phase 2; Java write methods are in the same classes.

- [ ] **Step 1-7 per file.** Round-trip each via Phase 2 reader.

```bash
git commit -m "cpp-common/lucene/codecs/lucene90: SegmentInfoFormat/FieldInfosFormat/CompoundFormat write halves (Phase 4 Task 13)"
```

---

## Task 14: Phase 4 round-trip integration test

**Files:**
- Create: `cpp-common/lucene/test_phase4_round_trip_main.cpp`
- Create: `cpp-common/lucene/test_fixtures/cpp_built_tiny/` — output of the test (committed for reproducibility)
- Create: `cpp-common/lucene/test_fixtures/OpenAndCount.java` — Java program that opens the cpp-built fixture via `DirectoryReader.open` and prints `numDocs` + per-field term counts

**Goal:** Build a tiny index (5 docs / 2 fields) entirely via cpp writers; open with cpp Phase 2 readers; assert every term, posting, stored field, norm matches the input. Then open the same directory via Java Lucene 9.7.0 and assert basic counts.

```cpp
// test_phase4_round_trip_main.cpp
int main(int argc, char** argv) {
  std::string outDir = argc > 1 ? argv[1] : "/tmp/cpp_built_tiny";
  // 1. Build the index via cpp writers.
  buildTinyIndex(outDir);  // calls Lucene90PostingsWriter, Lucene90BlockTreeTermsWriter,
                           // Lucene90CompressingStoredFieldsWriter, Lucene90NormsConsumer
  // 2. Open with cpp readers (Phase 2).
  auto dir = std::make_shared<NIOFSDirectory>(outDir);
  auto reader = DirectoryReader::open(outDir);  // cpp-lusearch Phase 3
  // 3. Verify.
  assert(reader->numDocs() == 5);
  // ... iterate every term/posting/storedField/norm and assert against expected
  std::printf("test_phase4_round_trip: passed\n");
  return 0;
}
```

```java
// OpenAndCount.java
public class OpenAndCount {
  public static void main(String[] args) throws Exception {
    Path d = Paths.get(args[0]);
    DirectoryReader r = DirectoryReader.open(NIOFSDirectory.open(d));
    System.out.printf("numDocs=%d%n", r.numDocs());
    for (LeafReaderContext ctx : r.leaves()) {
      LeafReader leaf = ctx.reader();
      for (FieldInfo fi : leaf.getFieldInfos()) {
        Terms t = leaf.terms(fi.name);
        if (t != null) System.out.printf("%s: %d terms%n", fi.name, t.size());
      }
    }
    r.close();
  }
}
```

- [ ] **Step 1: Implement `buildTinyIndex`.** Constructs each writer in the right order, calls `addDocument` for 5 hand-built docs, calls `commit`, closes all writers, writes `segments_N` + `_0.si`/`_0.fnm`/etc.

- [ ] **Step 2: cpp side round-trip** — assert all values match.

- [ ] **Step 3: Java side cross-validation** — build OpenAndCount.java, run it on the cpp-built dir, verify output.

- [ ] **Step 4: CMake + commit**

```cmake
add_executable(cpp_common_lucene_test_phase4_round_trip test_phase4_round_trip_main.cpp)
target_link_libraries(cpp_common_lucene_test_phase4_round_trip PRIVATE
    cpp_common_lucene_lucene90_postings_writer
    cpp_common_lucene_blocktree_terms_writer
    cpp_common_lucene_compressing_stored_fields_writer
    cpp_common_lucene_lucene90_norms_consumer
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_segment_infos
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_fs_directory)
add_test(NAME cpp_common_lucene_phase4_round_trip
         COMMAND cpp_common_lucene_test_phase4_round_trip /tmp/cpp_built_tiny)
set_tests_properties(cpp_common_lucene_phase4_round_trip PROPERTIES LABELS "unit")
```

```bash
git commit -m "cpp-common/lucene: Phase 4 round-trip integration test (Phase 4 Task 14)"
```

---

## Task 15: Phase 4 exit + Makefile umbrella

**Files:**
- Modify: top-level `Makefile` — add `test-cpp-lucene-phase4` target.
- Create: `cpp-common/lucene/PHASE4_EXIT.md`.

```makefile
.PHONY: test-cpp-lucene-phase4
test-cpp-lucene-phase4:
	@echo "Running cpp-common/lucene Phase 4 write-codec tests..."
	cd benchmarks/build && cmake .. && $(MAKE) -j4 \
	  cpp_common_lucene_test_bytes_store_write \
	  cpp_common_lucene_test_fst_node_hash \
	  cpp_common_lucene_test_fst_compiler \
	  cpp_common_lucene_test_skip_writer \
	  cpp_common_lucene_test_postings_writer \
	  cpp_common_lucene_test_blocktree_terms_writer \
	  cpp_common_lucene_test_lz4_compress \
	  cpp_common_lucene_test_stored_fields_writer \
	  cpp_common_lucene_test_norms_consumer \
	  cpp_common_lucene_test_phase4_round_trip
	cd benchmarks/build && ctest --output-on-failure -R '^cpp_common_lucene_(bytes_store_write|fst_node_hash|fst_compiler|skip_writer|postings_writer|blocktree_terms_writer|lz4_compress|stored_fields_writer|norms_consumer|phase4_round_trip)$$'
	@echo "Phase 4 tests: PASS"
```

PHASE4_EXIT.md sections:
- Goal recap.
- Tasks 1-15 with artifact paths.
- Tests passing — total ctest count after Phase 4 (~64+ unit tests).
- Phase 1+2+3 still green — `make test-cpp-lucene` (12), `make test-cpp-lucene-phase2` (21+2), `make test-cpp-lusearch-phase3` (Phase 3 unit tests; gate still xfail per Phase 3's exit doc).
- Known follow-ups / deferred:
  - Java cross-validation (`OpenAndCount.java`) is a manual run, not in CI.
  - Phase 5 (IndexingChain + DocumentsWriter) consumes these writers.
  - Merge paths in `FieldsConsumer::merge`, `NormsConsumer::merge` etc. all stub `UnsupportedOperationException` — Phase 7+ adds.
  - DeflateCompressor (HIGH_COMPRESSION mode) deferred — LZ4 only in Phase 4 tests.
- Phase 5 starting point.
- Files added.
- Commit history (Phase 4 commits).

```bash
git commit -m "cpp-common/lucene: Phase 4 exit summary + test-cpp-lucene-phase4 target (Phase 4 Task 15)"
```

---

## Phase 4 completion checklist

- [ ] All Phase 1+2+3 tests still green.
- [ ] All Phase 4 unit tests pass.
- [ ] `cpp_common_lucene_test_phase4_round_trip` produces byte-clean cpp-write → cpp-read round-trip.
- [ ] Java `OpenAndCount` opens the cpp-built index and reports the expected counts.
- [ ] `cpp-common/lucene/PHASE4_EXIT.md` committed.

If all pass: Phase 4 done. Next: Phase 5 (IndexingChain + DocumentsWriter + Document/Field) per design spec §6.5.

---

## Notes for executors

- **FSTCompiler (Task 3) and BlockTreeTermsWriter (Task 8)** are the two hardest classes. Each gets a full session.
- **Tests are round-trip against Phase 2 readers** — if a Phase 2 reader has a latent bug at the scale Phase 4 exercises, it surfaces here first. Fix in Phase 2 (separate commit), document in PHASE2_EXIT.md.
- **The Phase 3 gate failure (SegmentTermsEnum::seekExact at scale) does NOT block Phase 4.** Phase 4 tests use small fixtures (5 docs / a few terms) where the bug doesn't manifest. The arcs_ UAF fix from commit `c22b1a3` may already cover it for these sizes.
- **DocValuesFormat outside norms** is still out of scope — design spec §3 explicitly excludes it.
- **The cpp-built fixture may differ from a Java-built one byte-by-byte** (segment names, FST block ordering) — that's allowed per design spec §2 decision 2 (round-trip equivalence, not byte equivalence).
