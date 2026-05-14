# cpp-luindex Phase 5 — IndexingChain + DocumentsWriter Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Port Lucene 9.7.0's `Document`/`Field` API + `IndexingChain` orchestrator + `DocumentsWriter` per-thread machinery to C++17 so cpp code can drive document indexing through the same class graph Java does — modeled faithfully but executed single-threaded.

**Architecture:** Class-by-class transliteration mirroring Phases 2/4 (A3 fidelity rules from design spec §4). Each Java class → C++ class held via `shared_ptr` with virtual dispatch. The Phase 4 round-trip integration test (`test_phase4_round_trip_main.cpp`) drives writers manually; Phase 5 turns that orchestration into the same machinery Java uses. Single-threaded throughout: `synchronized` blocks become no-ops; `ReentrantLock` is omitted; `ConcurrentMap` becomes `std::unordered_map`; the thread pool always serves one ThreadState. The `IndexWriter::addDocument` user surface comes in Phase 7 — Phase 5 exposes `DocumentsWriter::addDocument(Document)` as the entry point.

**Tech Stack:** C++17, CMake 3.16+, Phase 1+2+3+4 static libs (`cpp_common_lucene_*`).

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.5, §3 (scope), §9 (risks)
- Phase 4 exit: `cpp-common/lucene/PHASE4_EXIT.md`
- Phase 4 integration test: `cpp-common/lucene/test_phase4_round_trip_main.cpp` — the manual orchestration this phase generalizes
- Vendored Lucene roots:
  - `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/document/` (Document, Field, FieldType, TextField, StringField, StoredField)
  - `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/` (IndexableField, IndexingChain, TermsHash, TermsHashPerField, ParallelPostingsArray, FreqProxTermsWriter, FreqProxTermsWriterPerField, FreqProxFields, DocInverter, DocumentsWriter, DocumentsWriterPerThread, DocumentsWriterPerThreadPool, DocumentsWriterFlushControl, FlushPolicy, FlushByRamOrCountsPolicy)

**Fidelity rules (carried from Phase 1/2/3/4):**
1. Java class → C++ class held via `shared_ptr`. Virtual dispatch on abstracts.
2. Each class in own `.hpp/.cpp` pair under namespace mirroring Java package.
3. Per-class STATIC library convention: `cpp_common_lucene_<snake>`.
4. `int64_t` everywhere Java has `long`. NEVER C++ `long`.
5. `lucene::IOException` / `IllegalArgumentException` etc. propagate as exceptions.
6. Forward decl over full include in headers.
7. Use nested namespace syntax `namespace lucene::index { ... }`. (clangd's C++17-extensions warning is an LSP artifact; build is C++17.)
8. Wrap narrowing literals with `static_cast<int32_t>(...)` if `-Wnarrowing` fires.

**Single-threaded simplifications (allowed for Phase 5):**
- `synchronized` blocks: omit (no-op).
- `ReentrantLock`/`Condition`: not used; methods that block-and-wait become unconditional execution.
- `ConcurrentHashMap` / `ConcurrentLinkedQueue`: use `std::unordered_map` / `std::queue` / `std::vector`.
- `ThreadLocal`: there is only one logical thread; just store a member.
- `DocumentsWriterPerThreadPool`: always returns the single pre-allocated `ThreadState`.
- `DocumentsWriterFlushControl`: tracks RAM/doc counts, fires flushes synchronously; no thread waiting.
- `DocumentsWriterDeleteQueue` / `BufferedUpdates`: stubbed (no deletes — DaCapo never deletes; spec §3 explicit).
- `LiveIndexWriterConfig`: minimal — only `maxBufferedDocs`, `RAMBufferSizeMB`, `Codec`, `IndexWriterConfig::OpenMode`, `Analyzer` (which Phase 5 stubs to whitespace tokenization until Phase 6).
- **Analyzer stub for Phase 5:** Phase 6 ports `StandardAnalyzer`. For Phase 5, we ship a minimal `WhitespaceAnalyzer` (split on whitespace, lowercase via ASCII tolower) — enough to drive the indexing chain and produce correct postings for Phase 5 tests. Real `StandardAnalyzer` swap-in is a Phase 6 line-count concern; the indexing chain treats Analyzer as opaque.

---

## File structure after this plan

**Created in `cpp-common/lucene/document/`:**
- `IndexableField.hpp` — abstract interface (the read side already had a forward-declared placeholder; Phase 5 promotes it to a full virtual interface)
- `FieldType.{hpp,cpp}` — IndexOptions / DocValuesType bag, mutable until frozen
- `Field.{hpp,cpp}` — concrete leaf class implementing IndexableField with all typed-value variants
- `StoredField.{hpp,cpp}`
- `TextField.{hpp,cpp}`
- `StringField.{hpp,cpp}`
- `Document.{hpp,cpp}` — list of `IndexableField` shared_ptr's

**Created in `cpp-common/lucene/index/` (indexing chain):**
- `ParallelPostingsArray.{hpp,cpp}` — base class for postings array growable structures
- `TermsHash.{hpp,cpp}` — abstract per-segment terms hash (ByteBlockPool-backed)
- `TermsHashPerField.{hpp,cpp}` — abstract per-field hash; manages BytesRefHash for term dedup, slice writers for posting bytes
- `FreqProxPostingsArray.{hpp,cpp}` — concrete ParallelPostingsArray subclass for `(termFreqs, lastDocCodes, lastDocs, lastPositions, lastOffsets)`
- `FreqProxTermsWriter.{hpp,cpp}` — concrete TermsHash that flushes via Phase 4's `Lucene90BlockTreeTermsWriter`
- `FreqProxTermsWriterPerField.{hpp,cpp}` — concrete TermsHashPerField; on `add`/`finish`, packs term postings into the per-field arrays
- `FreqProxFields.{hpp,cpp}` — implements `Fields` (Phase 2 read-side abstract) over the in-memory FreqProx state, so `Lucene90BlockTreeTermsWriter::write(Fields, NormsProducer)` can consume it directly
- `DocInverter.{hpp,cpp}` — token-stream consumer that drives `TermsHash` per-token
- `DocInverterPerField.{hpp,cpp}` — per-field token-stream loop: pulls TokenStream from Analyzer, walks tokens, calls TermsHashPerField::add
- `NormValuesWriter.{hpp,cpp}` — accumulates per-doc norms; flushes via Phase 4's `Lucene90NormsConsumer`
- `StoredFieldsConsumer.{hpp,cpp}` — wraps Phase 4's `Lucene90CompressingStoredFieldsWriter` with the per-doc start/finish lifecycle the chain expects
- `IndexingChain.{hpp,cpp}` — orchestrator: per-doc, dispatches each field to the appropriate per-field consumer; on flush, asks each consumer to write its segment files

**Created in `cpp-common/lucene/index/` (DocumentsWriter):**
- `LiveIndexWriterConfig.{hpp,cpp}` — minimal config bag (maxBufferedDocs, RAMBufferSizeMB, Codec)
- `IndexWriterConfig.hpp` — alias / inheritance per Java
- `FlushPolicy.{hpp,cpp}` — abstract decision API (`onInsert`, `onDelete`)
- `FlushByRamOrCountsPolicy.{hpp,cpp}` — concrete: flush when buffered docs > N or RAM > M
- `ThreadState.{hpp,cpp}` — owns one DocumentsWriterPerThread
- `DocumentsWriterPerThreadPool.{hpp,cpp}` — single-ThreadState pool (single-threaded)
- `DocumentsWriterPerThread.{hpp,cpp}` — owns IndexingChain + flush logic; addDocument; flush → segment files
- `DocumentsWriterFlushControl.{hpp,cpp}` — tracks buffer state, decides which DWPT to flush
- `DocumentsWriter.{hpp,cpp}` — top-level entry; addDocument + flushAllThreads + commit

**Created in `cpp-common/lucene/analysis/`:**
- `Analyzer.hpp` — minimal abstract: `tokenStream(fieldName, text) → TokenStream`
- `WhitespaceAnalyzer.{hpp,cpp}` — splits on ASCII whitespace, lowercases. **Stub for Phase 6**, but real enough for Phase 5 tests.
- `TokenStream.{hpp,cpp}` — minimal token iterator: `incrementToken() → bool` + accessors (term, position increment, offsets)
- The full Lucene attribute-source machinery (`AttributeSource`, `Attribute`, `AttributeImpl`, etc.) is **deferred to Phase 6** — Phase 5 uses a single concrete TokenStream class with inline accessor methods.

**Created tests:**
- `test_field_type_main.cpp`
- `test_document_main.cpp`
- `test_whitespace_analyzer_main.cpp`
- `test_freq_prox_postings_array_main.cpp`
- `test_terms_hash_per_field_main.cpp`
- `test_freq_prox_fields_main.cpp` — confirm FreqProxFields exposes the in-memory state as a valid Phase 2 `Fields`
- `test_indexing_chain_one_doc_main.cpp` — drive a single document through the chain and inspect TermsHashPerField + FreqProxPostingsArray state
- `test_documents_writer_flush_main.cpp` — the integration: drive 5 docs through DocumentsWriter, flush, open via Phase 2 readers, confirm contents match input

---

## Exit criterion (per design spec §6.5)

Phase 5 is done when all four hold:

1. **Phase 1+2+3+4 unit tests still pass** — `make test-cpp-lucene{,-phase2,-phase4}` and `make test-cpp-lusearch-phase3`.
2. **All new Phase 5 unit tests pass** — every new test binary green via `make test-cpp-lucene-phase5` (new umbrella).
3. **`test_indexing_chain_one_doc` green** — drive one document through the chain; assert FreqProxPostingsArray records the right (docFreq, totalTermFreq, position) tuples; assert TermsHashPerField term count matches input.
4. **`test_documents_writer_flush` green** — `DocumentsWriter::addDocument` for 5 docs, `flushAllThreads`, then open via cpp Phase 2 + Phase 3 `DirectoryReader::open()` and assert every term/posting/stored field/norm matches input. This is the Phase 4 round-trip test re-implemented through the IndexingChain instead of manual writer wiring.

---

## Task 1: IndexableField interface + FieldType

**Files:**
- Create: `cpp-common/lucene/index/IndexableField.hpp` — abstract interface (header-only).
- Create: `cpp-common/lucene/document/FieldType.{hpp,cpp}` — mutable IndexOptions/DocValuesType bag.
- Test: `cpp-common/lucene/test_field_type_main.cpp`.

**Reference Java:**
- `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/IndexableField.java` (85 lines)
- `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/document/FieldType.java` (554 lines)

`IndexableField` is the shape: `name() → string`, `fieldType() → const IndexableFieldType&`, `binaryValue()`, `stringValue()`, `numericValue()`, `tokenStream(Analyzer&, TokenStream* reuse) → shared_ptr<TokenStream>`. Plus `readerValue()` (return null if not a Reader-typed field — Phase 5 only handles String).

`IndexableFieldType` is a separate abstract: `stored() → bool`, `tokenized() → bool`, `omitNorms() → bool`, `indexOptions() → IndexOptions`, `docValuesType() → DocValuesType`. `FieldType` is the concrete mutable impl.

The Phase 4 plan + tests already use `cpp-common/lucene/index/FieldInfo.{hpp,cpp}` which has IndexOptions/DocValuesType enums — reuse those enum types here. Don't redefine them.

- [ ] **Step 1: Read Java source for `IndexableField` and `IndexableFieldType`** (interfaces).

- [ ] **Step 2: Read Java source for `FieldType` (concrete).** Take note of: `freeze()`, `checkIfFrozen()`, all setters/getters.

- [ ] **Step 3: Write `IndexableField.hpp`** — pure abstract. Forward-decl `IndexableFieldType`, `Analyzer`, `TokenStream`, `BytesRef`. Methods:

```cpp
namespace lucene::index {
class IndexableFieldType {
 public:
  virtual ~IndexableFieldType() = default;
  virtual bool stored() const = 0;
  virtual bool tokenized() const = 0;
  virtual bool omitNorms() const = 0;
  virtual IndexOptions indexOptions() const = 0;  // from FieldInfo.hpp
  virtual DocValuesType docValuesType() const = 0;
  virtual bool storeTermVectors() const { return false; }
  virtual bool storeTermVectorOffsets() const { return false; }
  virtual bool storeTermVectorPositions() const { return false; }
  virtual bool storeTermVectorPayloads() const { return false; }
};

class IndexableField {
 public:
  virtual ~IndexableField() = default;
  virtual const std::string& name() const = 0;
  virtual const IndexableFieldType& fieldType() const = 0;
  virtual std::shared_ptr<lucene::analysis::TokenStream> tokenStream(
      lucene::analysis::Analyzer& analyzer,
      std::shared_ptr<lucene::analysis::TokenStream> reuse) = 0;
  virtual lucene::util::BytesRef binaryValue() const = 0;
  virtual const std::string* stringValue() const = 0;
  virtual std::optional<int64_t> numericValueLong() const = 0;
  virtual std::optional<double> numericValueDouble() const = 0;
};
}  // namespace lucene::index
```

- [ ] **Step 4: Write `FieldType.hpp`** — concrete IndexableFieldType with all setters + `freeze()`. Replicate Java's exact field set: stored, tokenized, omitNorms, indexOptions, docValuesType, storeTermVectors{,Offsets,Positions,Payloads}, frozen flag. Setters throw `IllegalStateException` if frozen.

- [ ] **Step 5: Write `FieldType.cpp`** — out-of-line definitions; implement `clear()`/`copyFrom(other)` per Java.

- [ ] **Step 6: Write `test_field_type_main.cpp`** — exercise: default state matches Java defaults, setStored true/false, freeze() makes setters throw, copyFrom copies all flags.

- [ ] **Step 7: CMake**

```cmake
add_library(cpp_common_lucene_indexable_field INTERFACE)
target_include_directories(cpp_common_lucene_indexable_field INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

add_library(cpp_common_lucene_field_type STATIC document/FieldType.cpp)
target_include_directories(cpp_common_lucene_field_type PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_field_type PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_field_type PUBLIC cpp_common_lucene_field_infos)

add_executable(cpp_common_lucene_test_field_type test_field_type_main.cpp)
target_link_libraries(cpp_common_lucene_test_field_type PRIVATE cpp_common_lucene_field_type)
add_test(NAME cpp_common_lucene_field_type COMMAND cpp_common_lucene_test_field_type)
set_tests_properties(cpp_common_lucene_field_type PROPERTIES LABELS "unit")
```

- [ ] **Step 8: Build + run**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build
cmake .. > /dev/null 2>&1
make -j4 cpp_common_lucene_test_field_type
ctest -R '^cpp_common_lucene_field_type$' --output-on-failure
```

- [ ] **Step 9: Commit**

```bash
git add cpp-common/lucene/index/IndexableField.hpp \
        cpp-common/lucene/document/FieldType.{hpp,cpp} \
        cpp-common/lucene/test_field_type_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/document: IndexableField + FieldType (Phase 5 Task 1)"
```

---

## Task 2: Field + StoredField + TextField + StringField

**Files:**
- Create: `cpp-common/lucene/document/Field.{hpp,cpp}` — concrete IndexableField (the kitchen sink — string/binary/numeric/Reader payload variants).
- Create: `cpp-common/lucene/document/StoredField.{hpp,cpp}` — convenience for stored-only fields.
- Create: `cpp-common/lucene/document/TextField.{hpp,cpp}` — convenience for tokenized indexed fields.
- Create: `cpp-common/lucene/document/StringField.{hpp,cpp}` — convenience for not-tokenized indexed fields (single-token).

**Reference Java:** `Field.java` (622), `StoredField.java` (191), `TextField.java` (105), `StringField.java` (121).

The bulk is `Field`. Inner type tag: store one of (string / binary / number / Reader pointer). For Phase 5, **omit Reader-valued fields** — DaCapo's luindex uses string contents only. Fail loud if Reader is set.

- [ ] **Step 1: Read Java for all 4 classes.**

- [ ] **Step 2: Write `Field.hpp/.cpp`** — variant-style storage:

```cpp
class Field : public IndexableField {
 protected:
  std::shared_ptr<FieldType> type_;
  std::string name_;
  // value variants:
  std::optional<std::string> stringValue_;
  std::optional<lucene::util::BytesRef> bytesValue_;
  std::optional<int64_t> longValue_;
  std::optional<double> doubleValue_;
  // ... ctor overloads per Java
 public:
  // IndexableField overrides (delegate to variants)
};
```

Constructors mirror Java's overload set: `Field(name, value, FieldType)` for string + bytes + long + double.

- [ ] **Step 3: Write `StoredField.{hpp,cpp}`, `TextField.{hpp,cpp}`, `StringField.{hpp,cpp}`** — each is a thin subclass with a static frozen `FieldType` per Java pattern.

- [ ] **Step 4: Write `test_document_main.cpp`** — verify each Field subtype reports correct `fieldType()`, value type, and tokenization behavior.

- [ ] **Step 5: CMake** — per-class STATIC libs, link to `cpp_common_lucene_field_type`.

- [ ] **Step 6: Build + run + commit.**

```bash
git commit -m "cpp-common/lucene/document: Field/StoredField/TextField/StringField (Phase 5 Task 2)"
```

---

## Task 3: Document container

**Files:**
- Create: `cpp-common/lucene/document/Document.{hpp,cpp}` — list of `shared_ptr<IndexableField>`.

**Reference Java:** `Document.java` (252 lines).

- [ ] **Steps 1-7 standard pattern.** Methods: `add(field)`, `removeField(name)`, `removeFields(name)`, `getFields()`, `getFields(name)`, iteration, `get(name) → string`, `getBinaryValue(name)`. Internal storage: `std::vector<std::shared_ptr<IndexableField>>`.

```bash
git commit -m "cpp-common/lucene/document: Document container (Phase 5 Task 3)"
```

---

## Task 4: WhitespaceAnalyzer + TokenStream stub

**Files:**
- Create: `cpp-common/lucene/analysis/Analyzer.hpp` — abstract `tokenStream(fieldName, reader/text) → TokenStream`.
- Create: `cpp-common/lucene/analysis/TokenStream.{hpp,cpp}` — minimal: `bool incrementToken()`, `term()`, `positionIncrement()`, `startOffset()`, `endOffset()`, `reset()`, `close()`.
- Create: `cpp-common/lucene/analysis/WhitespaceAnalyzer.{hpp,cpp}` — split on ASCII whitespace, lowercase. Concrete TokenStream class lives in `WhitespaceAnalyzer.cpp` (private to it).

This is the deliberate Phase 5 scope cut: full `Analyzer`/`AttributeSource`/`Attribute*Impl` chain is Phase 6. Phase 5's `TokenStream` is a single concrete class with public accessors — no attribute machinery. The `IndexingChain` calls `tokenStream->reset()` then loops `incrementToken()`, reading `term()`, `positionIncrement()`, `startOffset()`, `endOffset()` directly — no AttributeSource indirection.

This is also why Phase 5's tests must NOT load real DaCapo lusearch indexes (they use StandardAnalyzer); the `test_documents_writer_flush` round-trip uses the same WhitespaceAnalyzer for both write and read. Phase 6 swaps the analyzer in.

- [ ] **Step 1: Write the abstracts.**
- [ ] **Step 2: Write `WhitespaceAnalyzer`** — for input string `"the quick brown fox"`, the TokenStream produces 4 tokens: `the` @ pos 1 offset [0,3), `quick` @ pos 1 offset [4,9), etc.
- [ ] **Step 3: Test** `test_whitespace_analyzer_main.cpp` — verify token output for several inputs (single word, multi-word, leading/trailing space, empty string).
- [ ] **Step 4: CMake + commit.**

```bash
git commit -m "cpp-common/lucene/analysis: WhitespaceAnalyzer + TokenStream stub (Phase 5 Task 4)"
```

---

## Task 5: ParallelPostingsArray

**Files:**
- Create: `cpp-common/lucene/index/ParallelPostingsArray.{hpp,cpp}`.

**Reference Java:** `ParallelPostingsArray.java`.

Base class for arrays-grow-by-doubling postings storage. Subclasses (FreqProxPostingsArray) add per-term tracking arrays. Methods: `bytesPerPosting()`, `newInstance(size)`, `copyTo(ParallelPostingsArray to, int numToCopy)`, `grow()`.

Internal: `int32_t size`, `int32_t[] textStarts`, `int32_t[] addressOffset`, `int32_t[] byteStarts`.

Use `std::vector<int32_t>` per array; resize on grow.

- [ ] **Steps 1-7 standard pattern.** No round-trip test; the test happens implicitly when FreqProxPostingsArray is exercised. **No commit yet — fold into Task 6.**

---

## Task 6: FreqProxPostingsArray

**Files:**
- Create: `cpp-common/lucene/index/FreqProxPostingsArray.{hpp,cpp}`.
- Test: `cpp-common/lucene/test_freq_prox_postings_array_main.cpp`.

**Reference Java:** `FreqProxTermsWriterPerField.java` — the inner class `FreqProxPostingsArray` (~30 lines).

Adds: `termFreqs[]`, `lastDocIDs[]`, `lastDocCodes[]`, `lastPositions[]`, `lastOffsets[]`. Each indexed by termID.

- [ ] **Step 1: Read Java.**
- [ ] **Step 2: Implement.**
- [ ] **Step 3: Test** — instantiate with size=4, set values for two termIDs, grow to 8, verify values copied.
- [ ] **Step 4: CMake + commit (combine Tasks 5 + 6).**

```bash
git commit -m "cpp-common/lucene/index: ParallelPostingsArray + FreqProxPostingsArray (Phase 5 Tasks 5-6)"
```

---

## Task 7: TermsHash + TermsHashPerField

**Files:**
- Create: `cpp-common/lucene/index/TermsHash.{hpp,cpp}` — abstract per-segment hash; owns `ByteBlockPool` + `IntBlockPool` + `BytesRefHash` (the latter already in cpp Phase 1).
- Create: `cpp-common/lucene/index/TermsHashPerField.{hpp,cpp}` — abstract per-field hash; manages slice writers, calls `newTerm()` / `addTerm()` virtual hooks on subclasses.
- Test: `cpp-common/lucene/test_terms_hash_per_field_main.cpp`.

**Reference Java:** `TermsHash.java` (104), `TermsHashPerField.java` (361).

Critical for memory-allocation fidelity (this is the per-doc inverted-index buffer).

- [ ] **Step 1: Read Java in full.** Note: `add(BytesRef text)` returns the termID; `start(IndexableField)` resets per-doc state; `writeByte(stream, byte)` writes into one of two slice streams (`stream=0` for doc/freq, `stream=1` for prox).

- [ ] **Step 2: Write `TermsHash.{hpp,cpp}`** — abstract base; constructors take `IntBlockPool::Allocator&`, `ByteBlockPool::Allocator&`, optional next-stage `TermsHash`. Methods: `flush(...)`, `abort()`, `reset()`, `newTermsHashPerField(...)` virtual.

- [ ] **Step 3: Write `TermsHashPerField.{hpp,cpp}`** — abstract; uses `BytesRefHash` for term-to-termID mapping. Per-term slice writers via `ByteSliceWriter`. Virtual hooks: `newTerm(int termID)`, `addTerm(int termID)`, `finish()`.

- [ ] **Step 4: Write the test** — drive a sequence of `add(token)` calls, verify termID assignment and per-term storage.

- [ ] **Step 5: CMake + commit.**

```bash
git commit -m "cpp-common/lucene/index: TermsHash + TermsHashPerField (Phase 5 Task 7)"
```

---

## Task 8: FreqProxTermsWriter + FreqProxTermsWriterPerField

**Files:**
- Create: `cpp-common/lucene/index/FreqProxTermsWriter.{hpp,cpp}` — concrete TermsHash; on `flush`, hands the in-memory state to `Lucene90BlockTreeTermsWriter` via `FreqProxFields` (Task 9).
- Create: `cpp-common/lucene/index/FreqProxTermsWriterPerField.{hpp,cpp}` — concrete TermsHashPerField; overrides `newTerm`/`addTerm` to record `(docID, freq, position, offsets)` into `FreqProxPostingsArray`.

**Reference Java:** `FreqProxTermsWriter.java` (538), `FreqProxTermsWriterPerField.java`.

- [ ] **Steps 1-5 standard pattern.** No standalone round-trip test here — `test_indexing_chain_one_doc` (Task 14) covers it.

```bash
git commit -m "cpp-common/lucene/index: FreqProxTermsWriter + FreqProxTermsWriterPerField (Phase 5 Task 8)"
```

---

## Task 9: FreqProxFields (in-memory Fields adapter)

**Files:**
- Create: `cpp-common/lucene/index/FreqProxFields.{hpp,cpp}` — implements Phase 2's `Fields` abstract over the in-memory `FreqProxTermsWriter` state.
- Test: `cpp-common/lucene/test_freq_prox_fields_main.cpp`.

**Reference Java:** `FreqProxFields.java` (544 lines).

This is the bridge: `Lucene90BlockTreeTermsWriter::write(Fields, NormsProducer)` accepts any `Fields`. `FreqProxFields` walks the in-memory hash + posting bytes and exposes them as `Terms`/`TermsEnum`/`PostingsEnum` matching the read-side interfaces from Phase 2.

- [ ] **Step 1: Read Java in full** — long file, dense.
- [ ] **Step 2: Implement.** Inner classes per Java: `FreqProxTerms`, `FreqProxTermsEnum`, `FreqProxPostingsEnum`, `FreqProxDocsEnum`.
- [ ] **Step 3: Test** — populate FreqProx state with 3 terms across 5 docs, walk via FreqProxTerms, assert each term's docFreq + totalTermFreq + per-doc positions match input.
- [ ] **Step 4: CMake + commit.**

```bash
git commit -m "cpp-common/lucene/index: FreqProxFields in-memory Fields adapter (Phase 5 Task 9)"
```

---

## Task 10: NormValuesWriter + StoredFieldsConsumer

**Files:**
- Create: `cpp-common/lucene/index/NormValuesWriter.{hpp,cpp}` — accumulates per-doc norm bytes; on `flush`, calls Phase 4's `Lucene90NormsConsumer::addNormsField`.
- Create: `cpp-common/lucene/index/StoredFieldsConsumer.{hpp,cpp}` — wraps Phase 4's `Lucene90CompressingStoredFieldsWriter`; per-doc `startDocument`/`writeField`/`finishDocument` lifecycle.

**Reference Java:** `NormValuesWriter.java`, `StoredFieldsConsumer.java`.

- [ ] **Steps 1-5 standard pattern.** No standalone test; covered by Task 14 integration.

```bash
git commit -m "cpp-common/lucene/index: NormValuesWriter + StoredFieldsConsumer (Phase 5 Task 10)"
```

---

## Task 11: DocInverter + DocInverterPerField

**Files:**
- Create: `cpp-common/lucene/index/DocInverter.{hpp,cpp}` — wraps a `TermsHash`; per-doc start/finish.
- Create: `cpp-common/lucene/index/DocInverterPerField.{hpp,cpp}` — per-field token loop: `analyzer->tokenStream(fieldName, fieldValue)`, walks tokens, calls `termsHashPerField->add(termBytes, isFirstTokenOfDoc)`. Tracks position increments + offsets.

**Reference Java:** `DocInverter.java`, `DocInverterPerField.java`.

- [ ] **Steps 1-5 standard pattern.** No standalone test; covered by Task 14.

```bash
git commit -m "cpp-common/lucene/index: DocInverter + DocInverterPerField (Phase 5 Task 11)"
```

---

## Task 12: LiveIndexWriterConfig + IndexWriterConfig

**Files:**
- Create: `cpp-common/lucene/index/LiveIndexWriterConfig.{hpp,cpp}` — bag of mutable settings.
- Create: `cpp-common/lucene/index/IndexWriterConfig.{hpp,cpp}` — initializer + freeze-on-attach pattern per Java.

**Reference Java:** `LiveIndexWriterConfig.java`, `IndexWriterConfig.java`.

Phase 5 only needs:
- `maxBufferedDocs` (default 1000)
- `RAMBufferSizeMB` (default 16.0)
- `Codec` (always Phase 4's Lucene95-equivalent)
- `Analyzer`
- `OpenMode` (`CREATE` only — Phase 5 doesn't support reopen)

- [ ] **Steps 1-5 standard pattern.**

```bash
git commit -m "cpp-common/lucene/index: LiveIndexWriterConfig + IndexWriterConfig (Phase 5 Task 12)"
```

---

## Task 13: IndexingChain + DefaultIndexingChain

**Files:**
- Create: `cpp-common/lucene/index/IndexingChain.{hpp,cpp}` — abstract orchestrator.
- Create: `cpp-common/lucene/index/DefaultIndexingChain.{hpp,cpp}` — concrete: per-field nested class `PerField` holds DocInverterPerField + (if stored) a slot in StoredFieldsConsumer + (if has norms) a slot in NormValuesWriter.

**Reference Java:** `IndexingChain.java` (1502 lines — biggest in Phase 5).

This is the orchestrator. `processDocument(int docID, Iterable<IndexableField>)`:
1. For each field in document: call `processField(...)`.
2. `processField`: lookup or create `PerField`; if stored → StoredFieldsConsumer.writeField; if indexed → DocInverterPerField.processFields; if has norms → NormValuesWriter.addValue.
3. After all fields: any per-doc finalization (norm flush, stored-fields finishDocument).

`flush(SegmentWriteState)`: emits `.tim/.tip/.tmd` (via FreqProxTermsWriter → BlockTreeTermsWriter), `.fdt/.fdx/.fdm` (StoredFieldsConsumer → CompressingStoredFieldsWriter), `.nvd/.nvm` (NormValuesWriter → Lucene90NormsConsumer), `.fnm` (Lucene94FieldInfosFormat::write), `.si` (Lucene90SegmentInfoFormat::write).

- [ ] **Steps 1-7 standard pattern.** **Budget: 1 full session — comparable to Phase 4 Task 8 (BlockTreeTermsWriter).**

```bash
git commit -m "cpp-common/lucene/index: IndexingChain + DefaultIndexingChain (Phase 5 Task 13)"
```

---

## Task 14: test_indexing_chain_one_doc

**Files:**
- Create: `cpp-common/lucene/test_indexing_chain_one_doc_main.cpp`.

**Goal:** Drive ONE document through `DefaultIndexingChain::processDocument`. Inspect resulting `FreqProxPostingsArray` state. Assert: 4 unique terms tracked, term freqs match, positions match.

- [ ] **Steps 1-5.** This is the first integration milestone — confirms the chain wiring is correct before adding DocumentsWriter.

```bash
git commit -m "cpp-common/lucene: test_indexing_chain_one_doc (Phase 5 Task 14)"
```

---

## Task 15: ThreadState + DocumentsWriterPerThreadPool

**Files:**
- Create: `cpp-common/lucene/index/ThreadState.{hpp,cpp}` — owns one DocumentsWriterPerThread + per-thread RAM accounting.
- Create: `cpp-common/lucene/index/DocumentsWriterPerThreadPool.{hpp,cpp}` — single-ThreadState pool (Phase 5 simplification).

**Reference Java:** `DocumentsWriterPerThreadPool.java` (203 lines).

- [ ] **Steps 1-5.**

```bash
git commit -m "cpp-common/lucene/index: ThreadState + DWPTPool (Phase 5 Task 15)"
```

---

## Task 16: FlushPolicy + FlushByRamOrCountsPolicy

**Files:**
- Create: `cpp-common/lucene/index/FlushPolicy.{hpp,cpp}` — abstract.
- Create: `cpp-common/lucene/index/FlushByRamOrCountsPolicy.{hpp,cpp}` — concrete; flush DWPT when bufferedDocs > maxBufferedDocs OR RAM > RAMBufferSizeMB.

**Reference Java:** `FlushPolicy.java` (87), `FlushByRamOrCountsPolicy.java` (107).

- [ ] **Steps 1-5.**

```bash
git commit -m "cpp-common/lucene/index: FlushPolicy + FlushByRamOrCountsPolicy (Phase 5 Task 16)"
```

---

## Task 17: DocumentsWriterPerThread

**Files:**
- Create: `cpp-common/lucene/index/DocumentsWriterPerThread.{hpp,cpp}`.

**Reference Java:** `DocumentsWriterPerThread.java` (734 lines).

Single DWPT owns:
- Per-DWPT `IndexingChain`
- Per-DWPT `SegmentInfo`
- Per-DWPT `FieldInfos.Builder`
- `addDocument(Iterable<IndexableField>)` → calls IndexingChain
- `flush()` → emit segment files via the chain's `flush(SegmentWriteState)`

`SegmentInfo` per DWPT needs a unique segment name (e.g. "_0", "_1" — managed by the parent `DocumentsWriter` via a counter).

- [ ] **Steps 1-7. Budget: 1 full session.** Many simplifications vs. Java due to single-threaded design.

```bash
git commit -m "cpp-common/lucene/index: DocumentsWriterPerThread (Phase 5 Task 17)"
```

---

## Task 18: DocumentsWriterFlushControl

**Files:**
- Create: `cpp-common/lucene/index/DocumentsWriterFlushControl.{hpp,cpp}`.

**Reference Java:** `DocumentsWriterFlushControl.java` (804 lines — heaviest in Phase 5 raw-line terms, but mostly thread-coordination code we DON'T port).

Single-threaded simplification: most of the file is `synchronized` block + `Condition.await()` orchestration. We keep the bookkeeping (RAM accounting, doc-count accounting) and drop the wait/signal logic.

- [ ] **Steps 1-7. Budget: 0.5 session** (huge file but deeply simplified).

```bash
git commit -m "cpp-common/lucene/index: DocumentsWriterFlushControl (Phase 5 Task 18)"
```

---

## Task 19: DocumentsWriter

**Files:**
- Create: `cpp-common/lucene/index/DocumentsWriter.{hpp,cpp}`.

**Reference Java:** `DocumentsWriter.java` (734 lines).

Top-level. Owns the pool + flush control. Public API: `addDocument(Document)`, `flushAllThreads()`, `close()`.

- [ ] **Steps 1-7.**

```bash
git commit -m "cpp-common/lucene/index: DocumentsWriter (Phase 5 Task 19)"
```

---

## Task 20: test_documents_writer_flush

**Files:**
- Create: `cpp-common/lucene/test_documents_writer_flush_main.cpp`.

**Goal — the Phase 5 exit gate.** Exercise the entire stack:
1. Create a temp directory.
2. Create `DocumentsWriter` with `WhitespaceAnalyzer`, `maxBufferedDocs=10`, default RAM.
3. Construct 5 documents with `path` (StringField) + `contents` (TextField) + `modified` (StoredField long), matching the Phase 4 test inputs.
4. `dw.addDocument(doc)` for each; then `dw.flushAllThreads()`.
5. Open the directory via `cpp-lusearch::DirectoryReader::open()` (Phase 3).
6. Assert: `numDocs == 5`, every term/posting/stored field/norm matches input — same assertions as `test_phase4_round_trip_main.cpp` (Task 14 of Phase 4) but driven via the IndexingChain instead of direct writer calls.

- [ ] **Steps 1-7. Budget: 0.5 session (test code is mostly mirrored from `test_phase4_round_trip_main.cpp`).**

```bash
git commit -m "cpp-common/lucene: test_documents_writer_flush integration (Phase 5 Task 20)"
```

---

## Task 21: PHASE5_EXIT.md + Makefile umbrella

**Files:**
- Modify: top-level `Makefile` — add `test-cpp-lucene-phase5` target.
- Create: `cpp-common/lucene/PHASE5_EXIT.md`.

```makefile
.PHONY: test-cpp-lucene-phase5
test-cpp-lucene-phase5:
	@echo "Running cpp-common/lucene Phase 5 indexing chain tests..."
	cd benchmarks/build && cmake .. && $(MAKE) -j4 \
	  cpp_common_lucene_test_field_type \
	  cpp_common_lucene_test_document \
	  cpp_common_lucene_test_whitespace_analyzer \
	  cpp_common_lucene_test_freq_prox_postings_array \
	  cpp_common_lucene_test_terms_hash_per_field \
	  cpp_common_lucene_test_freq_prox_fields \
	  cpp_common_lucene_test_indexing_chain_one_doc \
	  cpp_common_lucene_test_documents_writer_flush
	cd benchmarks/build && ctest --output-on-failure -R '^cpp_common_lucene_(field_type|document|whitespace_analyzer|freq_prox_postings_array|terms_hash_per_field|freq_prox_fields|indexing_chain_one_doc|documents_writer_flush)$$'
	@echo "Phase 5 tests: PASS"
```

PHASE5_EXIT.md sections (mirror PHASE4_EXIT.md structure):
- Goal recap.
- Tasks 1-21 with artifact paths + commit SHAs.
- Tests passing — total ctest count after Phase 5 (~72+ unit tests).
- Phase 1+2+3+4 still green.
- Known follow-ups / deferred:
  - WhitespaceAnalyzer is a stub — Phase 6 adds StandardAnalyzer.
  - No deletes (DocumentsWriterDeleteQueue / BufferedUpdates stubbed).
  - Single-segment indexing only — Phase 7 adds segment merging.
  - No `IndexWriter` user-facing API yet — Phase 7.
  - Multi-threaded indexing not validated; the ThreadState/Pool/FlushControl skeleton is faithful but execution is single-threaded.
- Phase 6 starting point: `analysis/StandardAnalyzer.{hpp,cpp}`, JFlex tables, AttributeSource attribute machinery.
- Files added.
- Commit history (Phase 5 commits).

```bash
git commit -m "cpp-common/lucene: Phase 5 exit summary + test-cpp-lucene-phase5 target (Phase 5 Task 21)"
```

---

## Phase 5 completion checklist

- [ ] All Phase 1+2+3+4 tests still green.
- [ ] All Phase 5 unit tests pass.
- [ ] `cpp_common_lucene_test_indexing_chain_one_doc` produces FreqProxPostingsArray state matching expected for one input document.
- [ ] `cpp_common_lucene_test_documents_writer_flush` builds an index via `DocumentsWriter::addDocument`, opens it via cpp Phase 2 + Phase 3 readers, asserts every term/posting/stored field/norm matches input.
- [ ] `cpp-common/lucene/PHASE5_EXIT.md` committed.

If all pass: Phase 5 done. Next: Phase 6 (StandardAnalyzer + AttributeSource attribute machinery) per design spec §6.6.

---

## Notes for executors

- **DefaultIndexingChain (Task 13) and DocumentsWriterPerThread (Task 17)** are the two hardest classes. Each gets a full session.
- **Phase 5 tests use WhitespaceAnalyzer end-to-end.** Don't mix in StandardAnalyzer-built fixtures from earlier phases — those won't analyze identically.
- **Single-threaded simplification is approved.** Anywhere Java has `synchronized` / `ReentrantLock` / `Condition.await()` / `ConcurrentHashMap`, port to single-threaded equivalents and document the simplification in the file's top comment.
- **Per-DWPT segment name allocation:** Phase 5's DocumentsWriter assigns segment names via an int counter (`"_0"`, `"_1"`, ...) maintained as a member; Java threads it through `IndexFileNames`. Phase 5 keeps the counter local — that simplification is fine since Phase 5 is single-threaded.
- **Memory accounting fidelity matters.** The Hertz/Berger study tracks per-class allocations; faithfully porting `BytesRefHash`, `ByteBlockPool`, `IntBlockPool`, `ParallelPostingsArray` (already done Phase 1) and the `FreqProxPostingsArray` per-term arrays gives the right allocation shape. Don't optimize them away.
- **The `test_documents_writer_flush` round-trip is a re-run of `test_phase4_round_trip_main.cpp`'s assertions** but driven by the chain. Reuse the assertion code path verbatim.
