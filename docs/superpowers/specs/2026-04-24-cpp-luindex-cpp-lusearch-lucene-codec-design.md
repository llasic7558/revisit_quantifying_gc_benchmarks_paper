# cpp-luindex + cpp-lusearch — Faithful Port of Lucene 9.7.0 Codec

**Date:** 2026-04-24
**Status:** Design approved, pending implementation plan
**Scope:** Unified spec covering (a) a new `cpp-luindex` port of the DaCapo luindex benchmark, (b) a new shared `cpp-common/lucene/` Lucene 9.7.0 codec (read + write), and (c) a retrofit of `cpp-lusearch` from its Phase γ/δ simplified-format reader to the Lucene-native read path.

**Related:**
- Umbrella spec: `2026-04-22-cpp-faithful-ports-design.md` (tiers luindex/lusearch "Hard, Lucene last, with a dedicated plan" — this is that plan).
- Pilot spec: `2026-04-22-cpp-biojava-pilot-design.md` (Outcome Y — class-graph cost dominates; A3-style chosen).
- c-luindex transliteration spec: `2026-04-22-c-luindex-lucene-transliteration-design.md` (provides the JFlex scanner state tables to copy verbatim into the C++ analyzer).
- cpp-lusearch Phase γ/δ: `2026-04-23-cpp-lusearch-design.md` (current simplified-format reader being retired here).

---

## 1. Goal

A unified C++ port of DaCapo luindex plus a cpp-lusearch retrofit, both sitting on a shared faithful port of Lucene 9.7.0's codec90 read/write pair. When complete:

- `cpp-luindex/` builds Lucene indexes that stock Java `DirectoryReader.open()` can read.
- `cpp-lusearch/` reads Lucene-native indexes directly; the current simplified-format path is retired.
- Both ports are A3-style: Java class graph mirrored with `shared_ptr` + virtuals; Java primitive arrays kept as C++ primitives (no boxing).

This operationalizes the umbrella spec's "Hard" tier for luindex + lusearch and delivers the first cpp-* port where the on-disk format is compatible with stock Java Lucene.

## 2. Top-level decisions (agreed during brainstorming)

1. **Codec fidelity:** Option B — port the full Lucene 9.7.0 codec read/write pair; no simplified format, no shim. The on-disk bytes are compatible with stock Java Lucene.
2. **Validation target:** Round-trip equivalence (not byte equivalence). cpp-luindex's output must be readable by stock Java `DirectoryReader.open()`; search results via the full four-way cross product (Java/cpp × read/write) must agree on result sets. Format is compatible; segment names, FST block order, and other non-semantic bytes may differ.
3. **Analyzer chain:** Re-ported to C++ A3 style — real class hierarchy with virtuals, `shared_ptr`-held attribute objects, `AttributeSource` preserved. JFlex scanner state tables copied verbatim from `c-luindex/std_tokenizer_impl.c`; reusing c-luindex's C tokenizer via `extern "C"` was rejected because it would hide the analyzer chain's class-graph cost.
4. **Scope:** Single unified spec covering cpp-luindex + cpp-lusearch retrofit + shared codec. The codec's read and write halves are inseparable (shared FST, packed-int tables, ForUtil, block layout); splitting into two specs would force the same work to straddle both.
5. **Phasing order:** Read-side first, then write-side. After Phase 3, cpp-lusearch can read any Java-produced Lucene index — strong validation signal before writers exist. FST traversal before FST build.

## 3. Scope

**In scope:**
- `cpp-luindex/` — new directory, full port of DaCapo luindex.
- `cpp-common/lucene/store/` — Directory, IndexInput, IndexOutput, DataInput, DataOutput, buffered/checksum variants, locks.
- `cpp-common/lucene/util/` — PackedInts, ForUtil, ByteBlockPool, IntBlockPool, BytesRefHash, ArrayUtil, UnicodeUtil.
- `cpp-common/lucene/util/fst/` — FST read (traversal) and write (builder + suffix-sharing minimization).
- `cpp-common/lucene/codecs/` — abstract Codec, PostingsFormat, StoredFieldsFormat, NormsFormat, FieldInfosFormat, SegmentInfoFormat, CompoundFormat.
- `cpp-common/lucene/codecs/lucene90/` — Lucene90Codec and all its concrete format classes (postings reader + writer, stored fields reader + writer, norms producer + consumer).
- `cpp-common/lucene/codecs/blocktree/` — BlockTreeTermsReader + BlockTreeTermsWriter.
- `cpp-common/lucene/analysis/` — TokenStream/Tokenizer/TokenFilter/Analyzer hierarchy + AttributeSource + StandardAnalyzer + StandardTokenizer + LowerCaseFilter + attribute classes.
- `cpp-common/lucene/index/` — IndexWriter, IndexWriterConfig, DocumentsWriter, IndexingChain, DocInverter, TermsHash, FreqProxTermsWriter, StoredFieldsConsumer, NormsConsumer, SegmentInfo/SegmentInfos, FieldInfo/FieldInfos, DirectoryReader (extended).
- `cpp-common/lucene/document/` — Document, Field, FieldType, TextField, StringField, StoredField.
- `cpp-lusearch/` — retrofit SegmentReader + IndexReader to use Lucene90Codec; retire simplified-format loader.

**Explicitly out of scope:**
- Byte-identical output to Java Lucene (round-trip equivalence is the contract — §2 decision 2).
- Concurrent indexing. DocumentsWriter's thread-state machinery is modeled for fidelity but run with one thread.
- IndexWriter features not used by DaCapo luindex: `updateDocument`, deletions, soft-deletes, faceting, points, knn, vector search, sorting-on-index.
- Codec formats other than Lucene90. Lucene90DocValues is in scope *only* for NumericDocValues + norms (DaCapo indexes norms).
- Non-default merge policies. `NoMergePolicy` is used; `TieredMergePolicy` exists only as a stub referenced by default config wiring.
- Byte-level fidelity to `segments_N` (timestamps, commit IDs differ between runs).
- Rebuilding cpp-biojava or other cpp-* ports.

## 4. Fidelity rules

These settle dozens of downstream decisions in advance.

1. **Type-level fidelity.** Java `class X` → C++ `class X` held via `shared_ptr<X>`. Java `int[]` / `byte[]` / `char[]` → C++ `std::vector<int>` / `std::vector<uint8_t>` / `std::vector<uint16_t>`, or raw `T*` when the Java code uses direct array access (e.g., JFlex scanner tables). No `shared_ptr<Integer>`. No `std::vector<shared_ptr<uint8_t>>`. Primitives stay primitive.
2. **Abstract classes and interfaces → C++ abstract classes with virtual methods.** `TokenStream`, `Analyzer`, `Query`, `Weight`, `Scorer`, `PostingsEnum`, `TermsEnum`, `Collector`, `Directory`, `IndexInput`, `IndexOutput` all get real virtual hierarchies. Dispatch cost is part of what the study measures.
3. **Inner classes → nested C++ classes.** Preserves the class graph's nesting structure.
4. **`final` Java fields → `const` C++ fields** where it doesn't fight `shared_ptr` ergonomics.
5. **Static singletons → C++ Meyers function-local statics.** No `shared_ptr` around singletons — they outlive everything.
6. **Thread-locals.** Lucene uses `CloseableThreadLocal` extensively; model as a single owner-keyed registry with a `thread_local std::unordered_map<void*, shared_ptr<T>>` keyed by owning object address, cleared on owner destruction.
7. **Unicode.** UTF-16 throughout analyzer and codec, matching Java `char`. UTF-8 only on-the-wire at BytesRef boundaries. `std::u16string` / `uint16_t*` internally.
8. **Exceptions.** Java checked exceptions → C++ exceptions. `IOException` → custom `lucene::IOException` class hierarchy. No error-code returns.
9. **Package layout mirrors Java.** `org.apache.lucene.codecs.lucene90.Lucene90PostingsWriter` → `cpp-common/lucene/codecs/lucene90/Lucene90PostingsWriter.{hpp,cpp}`. Namespace `lucene::codecs::lucene90`.

### 4.1 Reference source tree

Lucene 9.7.0 source is already vendored at `cpp-lusearch/upstream/lucene-9.7.0/` and `c-luindex/vendor/lucene-9.7.0/`. Each ported class has a direct Java counterpart in that tree; the port is a class-by-class transliteration against that pinned version. Pin is `9.7.0` exactly — not 9.x HEAD — because block formats evolve across minor versions.

## 5. Architecture

### 5.1 End-to-end data flow

```
cpp-luindex driver (Luindex.cpp, mirrors DaCapo Luindex.java)
    │
    ▼
IndexWriter ─── DocumentsWriter ─── DocumentsWriterPerThread (1 active)
    │                                    │
    │                                    ▼
    │                              IndexingChain
    │                                    │
    │                    ┌───────────────┼───────────────┐
    │                    ▼               ▼               ▼
    │              DocInverter    StoredFieldsConsumer  NormsConsumer
    │                    │               │               │
    │                    ▼               │               │
    │              TermsHashPerField     │               │
    │               (ByteBlockPool,      │               │
    │                IntBlockPool,       │               │
    │                BytesRefHash)       │               │
    │                    │               │               │
    │                    ▼               ▼               ▼
    │         Lucene90PostingsWriter   CompressingSFW   Lucene90NormsConsumer
    │         BlockTreeTermsWriter     (.fdt/.fdx/.fdm) (.nvd/.nvm)
    │         (.doc/.pos/.pay,.tim/.tip)
    │                    │
    ▼                    ▼
  SegmentInfos ── .si, segments_N, compound file
  (via Directory → IndexOutput)

                        ▲
                        │  round-trip gate
                        │
cpp-lusearch driver ── IndexSearcher ── IndexReader ── SegmentReader
    │                                                   │
    │                           ┌───────────────────────┼───────────────────────┐
    │                           ▼                       ▼                       ▼
    │                   Lucene90PostingsReader    CompressingSFR         Lucene90NormsProducer
    │                   BlockTreeTermsReader      (.fdt/.fdx/.fdm)       (.nvd/.nvm)
    │                   FST traversal
    │                   (.doc/.pos/.pay,.tim/.tip)
    │                           │                       │                       │
    │                           └──────────── shared ───┼───────────────────────┘
    │                                                   ▼
    │                                           IndexInput (via Directory)
    ▼
  BooleanQuery/TermQuery/TermScorer/TopDocsCollector  (already exist — Phase γ/δ)
```

### 5.2 Repo layout

```
benchmarks/
├── cpp-common/
│   └── lucene/
│       ├── store/                                            NEW
│       │   ├── Directory.{hpp,cpp}       (abstract)
│       │   ├── FSDirectory.{hpp,cpp}
│       │   ├── NIOFSDirectory.{hpp,cpp}  (default impl)
│       │   ├── MMapDirectory.{hpp,cpp}   (available, not default)
│       │   ├── IndexInput.{hpp,cpp}      (abstract)
│       │   ├── IndexOutput.{hpp,cpp}     (abstract)
│       │   ├── DataInput.{hpp,cpp}       (abstract)
│       │   ├── DataOutput.{hpp,cpp}      (abstract)
│       │   ├── BufferedIndexInput/Output.{hpp,cpp}
│       │   ├── ChecksumIndexInput.{hpp,cpp}
│       │   ├── BufferedChecksumIndexInput.{hpp,cpp}
│       │   ├── IOContext.{hpp,cpp}
│       │   ├── Lock.{hpp,cpp}
│       │   └── NoLockFactory.{hpp,cpp}
│       ├── util/                                             NEW
│       │   ├── packed/
│       │   │   ├── PackedInts.{hpp,cpp}
│       │   │   ├── DirectReader.{hpp,cpp}
│       │   │   ├── DirectWriter.{hpp,cpp}
│       │   │   └── MonotonicBlockPackedReader/Writer.{hpp,cpp}
│       │   ├── fst/
│       │   │   ├── FST.{hpp,cpp}
│       │   │   ├── FSTEnum.{hpp,cpp}
│       │   │   ├── BytesRefFSTEnum.{hpp,cpp}
│       │   │   ├── Builder.{hpp,cpp}             (write-side — Phase 4)
│       │   │   ├── NodeHash.{hpp,cpp}            (write-side — Phase 4)
│       │   │   ├── BytesStore.{hpp,cpp}
│       │   │   ├── Outputs.{hpp,cpp}             (abstract)
│       │   │   └── ByteSequenceOutputs.{hpp,cpp}
│       │   ├── ByteBlockPool.{hpp,cpp}
│       │   ├── IntBlockPool.{hpp,cpp}
│       │   ├── BytesRefHash.{hpp,cpp}
│       │   ├── ArrayUtil.{hpp,cpp}
│       │   ├── UnicodeUtil.{hpp,cpp}
│       │   └── BytesRef.{hpp,cpp}                 (EXISTS — extend)
│       ├── codecs/
│       │   ├── Codec.{hpp,cpp}                    (abstract)
│       │   ├── PostingsFormat.{hpp,cpp}           (abstract)
│       │   ├── StoredFieldsFormat.{hpp,cpp}       (abstract)
│       │   ├── NormsFormat.{hpp,cpp}              (abstract)
│       │   ├── FieldInfosFormat.{hpp,cpp}         (abstract)
│       │   ├── SegmentInfoFormat.{hpp,cpp}        (abstract)
│       │   ├── CompoundFormat.{hpp,cpp}           (abstract)
│       │   ├── blocktree/
│       │   │   ├── BlockTreeTermsReader.{hpp,cpp}    Phase 2
│       │   │   ├── BlockTreeTermsWriter.{hpp,cpp}    Phase 4
│       │   │   ├── FieldReader.{hpp,cpp}
│       │   │   ├── SegmentTermsEnum.{hpp,cpp}
│       │   │   ├── SegmentTermsEnumFrame.{hpp,cpp}
│       │   │   ├── IntersectTermsEnum.{hpp,cpp}
│       │   │   └── Stats.{hpp,cpp}
│       │   └── lucene90/
│       │       ├── Lucene90Codec.{hpp,cpp}
│       │       ├── Lucene90PostingsFormat.{hpp,cpp}
│       │       ├── Lucene90PostingsReader.{hpp,cpp}    Phase 2
│       │       ├── Lucene90PostingsWriter.{hpp,cpp}    Phase 4
│       │       ├── PushPostingsWriterBase.{hpp,cpp}    (abstract)
│       │       ├── ForUtil.{hpp,cpp}                   (generated — gen_ForUtil.py)
│       │       ├── gen_ForUtil.py                      (copied from Lucene)
│       │       ├── PForUtil.{hpp,cpp}
│       │       ├── BlockDocsEnum.{hpp,cpp}
│       │       ├── EverythingEnum.{hpp,cpp}
│       │       ├── BlockImpactsDocsEnum.{hpp,cpp}
│       │       ├── BlockImpactsPostingsEnum.{hpp,cpp}
│       │       ├── Lucene90NormsFormat.{hpp,cpp}
│       │       ├── Lucene90NormsProducer.{hpp,cpp}     Phase 2
│       │       ├── Lucene90NormsConsumer.{hpp,cpp}     Phase 4
│       │       ├── Lucene90FieldInfosFormat.{hpp,cpp}
│       │       ├── Lucene90SegmentInfoFormat.{hpp,cpp}
│       │       ├── Lucene90CompoundFormat.{hpp,cpp}
│       │       └── compressing/
│       │           ├── CompressingStoredFieldsReader.{hpp,cpp}    Phase 2
│       │           ├── CompressingStoredFieldsWriter.{hpp,cpp}    Phase 4
│       │           ├── CompressingStoredFieldsFormat.{hpp,cpp}
│       │           ├── LZ4.{hpp,cpp}
│       │           └── DeflateCompressor.{hpp,cpp}
│       ├── analysis/                                        NEW — Phase 6
│       │   ├── TokenStream.{hpp,cpp}        (abstract)
│       │   ├── Tokenizer.{hpp,cpp}          (abstract)
│       │   ├── TokenFilter.{hpp,cpp}        (abstract)
│       │   ├── Analyzer.{hpp,cpp}           (abstract)
│       │   ├── AnalyzerWrapper.{hpp,cpp}
│       │   ├── AttributeSource.{hpp,cpp}
│       │   ├── Attribute.{hpp,cpp}
│       │   ├── AttributeImpl.{hpp,cpp}
│       │   ├── AttributeFactory.{hpp,cpp}
│       │   ├── AttributeReflector.{hpp,cpp}
│       │   ├── CharacterUtils.{hpp,cpp}
│       │   ├── tokenattributes/
│       │   │   ├── CharTermAttribute{Impl}.{hpp,cpp}
│       │   │   ├── OffsetAttribute{Impl}.{hpp,cpp}
│       │   │   ├── TypeAttribute{Impl}.{hpp,cpp}
│       │   │   └── PositionIncrementAttribute{Impl}.{hpp,cpp}
│       │   └── standard/
│       │       ├── StandardAnalyzer.{hpp,cpp}
│       │       ├── StandardTokenizer.{hpp,cpp}
│       │       ├── StandardTokenizerImpl.{hpp,cpp}  (JFlex tables copied from c-luindex)
│       │       └── LowerCaseFilter.{hpp,cpp}
│       ├── document/                                        NEW — Phase 5
│       │   ├── Document.{hpp,cpp}
│       │   ├── Field.{hpp,cpp}
│       │   ├── FieldType.{hpp,cpp}
│       │   ├── TextField.{hpp,cpp}
│       │   ├── StringField.{hpp,cpp}
│       │   ├── StoredField.{hpp,cpp}
│       │   └── IndexableField.{hpp,cpp}  (abstract)
│       ├── index/                                           NEW — Phases 5+7
│       │   ├── IndexWriter.{hpp,cpp}
│       │   ├── IndexWriterConfig.{hpp,cpp}
│       │   ├── LiveIndexWriterConfig.{hpp,cpp}
│       │   ├── DocumentsWriter.{hpp,cpp}
│       │   ├── DocumentsWriterPerThread.{hpp,cpp}
│       │   ├── DocumentsWriterFlushControl.{hpp,cpp}
│       │   ├── DocumentsWriterPerThreadPool.{hpp,cpp}
│       │   ├── ThreadState.{hpp,cpp}
│       │   ├── FlushPolicy.{hpp,cpp}
│       │   ├── FlushByRamOrCountsPolicy.{hpp,cpp}
│       │   ├── IndexingChain.{hpp,cpp}
│       │   ├── DefaultIndexingChain.{hpp,cpp}
│       │   ├── DocInverter.{hpp,cpp}
│       │   ├── DocInverterPerField.{hpp,cpp}
│       │   ├── TermsHash.{hpp,cpp}
│       │   ├── TermsHashPerField.{hpp,cpp}
│       │   ├── FreqProxTermsWriter.{hpp,cpp}
│       │   ├── FreqProxTermsWriterPerField.{hpp,cpp}
│       │   ├── FreqProxPostingsArray.{hpp,cpp}
│       │   ├── StoredFieldsConsumer.{hpp,cpp}
│       │   ├── NormsConsumer.{hpp,cpp}
│       │   ├── NormValuesWriter.{hpp,cpp}
│       │   ├── SegmentInfo.{hpp,cpp}
│       │   ├── SegmentInfos.{hpp,cpp}
│       │   ├── SegmentCommitInfo.{hpp,cpp}
│       │   ├── SegmentReader.{hpp,cpp}        (EXISTS — extend to Lucene-native)
│       │   ├── SegmentWriteState.{hpp,cpp}
│       │   ├── SegmentReadState.{hpp,cpp}
│       │   ├── FieldInfo.{hpp,cpp}
│       │   ├── FieldInfos.{hpp,cpp}
│       │   ├── DirectoryReader.{hpp,cpp}      (EXISTS minimal — extend)
│       │   ├── MergePolicy.{hpp,cpp}          (abstract)
│       │   ├── NoMergePolicy.{hpp,cpp}        (used by DaCapo)
│       │   ├── TieredMergePolicy.{hpp,cpp}    (stub — referenced by default config)
│       │   ├── MergeScheduler.{hpp,cpp}
│       │   ├── SerialMergeScheduler.{hpp,cpp}
│       │   ├── IndexFileDeleter.{hpp,cpp}
│       │   └── IndexFileNames.{hpp,cpp}
│       └── (existing headers — TermQuery, TermScorer, TopDocs, etc., untouched)
├── cpp-luindex/                                             NEW
│   ├── CMakeLists.txt
│   ├── main.cpp                    (mirrors DaCapo Luindex.java driver)
│   ├── Luindex.{hpp,cpp}           (indexing loop, directory walk)
│   ├── test_packed_ints            (Phase 1 test binary)
│   ├── test_fs_directory           (Phase 1)
│   ├── test_bytes_ref_hash         (Phase 1)
│   ├── test_byte_block_pool        (Phase 1)
│   ├── test_postings_reader        (Phase 2)
│   ├── test_blocktree_terms_reader (Phase 2)
│   ├── test_fst_read               (Phase 2)
│   ├── test_stored_fields_reader   (Phase 2)
│   ├── test_norms_producer         (Phase 2)
│   ├── test_field_infos_read       (Phase 2)
│   ├── test_postings_writer        (Phase 4)
│   ├── test_blocktree_terms_writer (Phase 4)
│   ├── test_fst_write              (Phase 4)
│   ├── test_stored_fields_writer   (Phase 4)
│   ├── test_norms_consumer         (Phase 4)
│   ├── test_indexing_chain_one_doc (Phase 5)
│   ├── test_freq_prox_postings_array (Phase 5)
│   ├── test_terms_hash_per_field   (Phase 5)
│   ├── test_documents_writer_flush (Phase 5)
│   ├── test_std_tokenizer_cpp      (Phase 6)
│   ├── test_lowercase_filter_cpp   (Phase 6)
│   ├── test_std_analyzer_cpp       (Phase 6)
│   ├── test_index_writer_add_flush_commit (Phase 7)
│   ├── test_index_writer_multi_segment    (Phase 7)
│   └── test_cpp_luindex_equivalence.py    (Phase 9 pytest gate)
└── cpp-lusearch/                                            EXISTS — retrofit in Phase 3
    ├── (existing Phase γ/δ code; SegmentReader rewired to Lucene-native)
    ├── (simplified-format loader retired)
    └── test_lusearch_equivalence.py  (updated to point at Java-produced fixtures)
```

### 5.3 Build integration

- `cpp-common/lucene/` compiles into a single static library `libcpp_lucene.a` linked by both `cpp-luindex` and `cpp-lusearch`. Dedupes the several Phase δ libs in cpp-lusearch's current CMakeLists (consolidated as part of Phase 3).
- `-DLUCENE_ASSERT` build flag preserves Java `assert` calls in debug; off in release.
- Headers use `#pragma once`. Forward declarations in headers; full includes in `.cpp`. (Phase γ taught us the cost of transitive include blowup.)
- Public API lives in `.hpp`; implementation-only helpers in anonymous namespaces inside `.cpp`.

## 6. Phasing

Nine phases. Each phase has an exit criterion; Phase N+1 does not start until Phase N's tests pass.

| Phase | Summary | Sessions | Cumulative |
|---|---|---:|---:|
| 1 | Shared low-level primitives (Directory/IO, PackedInts, pools, BytesRefHash) | 3 | 3 |
| 2 | Read-side codec (postings reader, blocktree reader, FST read, stored fields reader, norms producer) | 4 | 7 |
| 3 | cpp-lusearch retrofit to Lucene-native reads + gate | 2 | 9 |
| 4 | Write-side codec (postings writer, blocktree writer, FST build, stored fields writer, norms consumer) | 5 | 14 |
| 5 | IndexingChain + DocumentsWriter + Document/Field | 3 | 17 |
| 6 | Analyzer chain re-ported to C++ A3 | 2 | 19 |
| 7 | IndexWriter orchestration + config + flush/commit | 2 | 21 |
| 8 | cpp-luindex driver | 1 | 22 |
| 9 | Round-trip equivalence gate (four-way) | 1 | 23 |

### 6.1 Phase 1 — Shared low-level primitives (sessions 1–3)

**Store:** `Directory` (abstract), `FSDirectory`, `NIOFSDirectory` (default), `MMapDirectory` (available); `IndexInput`, `IndexOutput`, `DataInput`, `DataOutput`; `BufferedIndexInput`, `BufferedIndexOutput`; `ChecksumIndexInput`, `BufferedChecksumIndexInput`; `IOContext`; `Lock`, `NoLockFactory`.

**Util:** `PackedInts` facade + `DirectReader` / `DirectWriter` at all widths 1..64; `ByteBlockPool`, `IntBlockPool`; `BytesRefHash`; `ArrayUtil`, `UnicodeUtil`.

**Exit:** unit tests round-trip packed ints at every width; `NIOFSDirectory` round-trips a file; `BytesRefHash` passes add/find/rehash.

### 6.2 Phase 2 — Read-side codec (sessions 4–7)

**Codec plumbing:** abstract `Codec`, `PostingsFormat`, `StoredFieldsFormat`, `NormsFormat`, `FieldInfosFormat`, `SegmentInfoFormat`, `CompoundFormat`; `Lucene90Codec` wiring the concretes.

**FST read:** `FST`, `FSTEnum`, `BytesRefFSTEnum`, `Outputs`, `ByteSequenceOutputs`, `BytesStore`.

**Postings:** `Lucene90PostingsReader`, `Lucene90PostingsFormat`, `ForUtil` (generated by `gen_ForUtil.py` copied from Lucene), `PForUtil`, `BlockDocsEnum`, `EverythingEnum`, `BlockImpactsDocsEnum`, `BlockImpactsPostingsEnum`.

**Terms:** `BlockTreeTermsReader`, `FieldReader`, `SegmentTermsEnum`, `SegmentTermsEnumFrame`, `IntersectTermsEnum`, `Stats`.

**Stored fields:** `CompressingStoredFieldsReader`, `CompressingStoredFieldsFormat`, `LZ4` decompressor, `DeflateDecompressor`.

**Norms:** `Lucene90NormsFormat`, `Lucene90NormsProducer`.

**Field infos + segment info:** `FieldInfos`, `FieldInfo`, `Lucene90FieldInfosFormat`, `SegmentInfos`, `Lucene90SegmentInfoFormat`, `SegmentInfo`.

**Exit:** cpp readers open each Phase-2 fixture (§7.2) and enumerate terms, postings, stored fields, and norms; dumps diff bit-exact against Java-produced dumps.

### 6.3 Phase 3 — cpp-lusearch retrofit + gate (sessions 8–9)

- Rewire `cpp-lusearch/SegmentReader.cpp` and `IndexReader.cpp` to instantiate `Lucene90Codec` and open directories via the real codec plumbing.
- Retire the simplified-format loader (keep behind a compile-time flag until Phase 9 passes, then delete).
- Consolidate cpp-lusearch's `CMakeLists.txt` onto the new `libcpp_lucene.a`.
- Update `test_lusearch_equivalence.py` to point at Java-produced fixtures from `dacapo-luindex.jar` output.

**Gate:** cpp-lusearch opens a Java-produced Lucene index (DaCapo output on the Shakespeare corpus) and produces byte-identical search results to Java DaCapo lusearch on the same index for the full query set. Read-side correctness confirmed before any writer exists.

### 6.4 Phase 4 — Write-side codec (sessions 10–14)

**FST write:** `FSTBuilder`, `NodeHash` (suffix-sharing minimization), `BytesStore` write path.

**Postings write:** `Lucene90PostingsWriter`, block packing (128-int blocks with skip data), `PushPostingsWriterBase`.

**Terms write:** `BlockTreeTermsWriter`, per-field `TermsWriter`, block-auto-prefix logic, `PendingEntry` / `PendingTerm` / `PendingBlock` hierarchy.

**Stored fields write:** `CompressingStoredFieldsWriter`, chunk framing, `LZ4` compressor.

**Norms write:** `Lucene90NormsConsumer`.

**Segment info + field infos + compound:** writer halves of all three.

**Exit:** round-trip test — hand-build a small index with cpp writers, read with Phase 2 readers, values match. Write the same hand-built index with Java Lucene 9.7.0, open with cpp readers, values match.

### 6.5 Phase 5 — IndexingChain + DocumentsWriter (sessions 15–17)

**Documents:** `Document`, `Field`, `FieldType`, `TextField`, `StringField`, `StoredField`, `IndexableField`.

**Indexing chain (class-graph-heavy — the methodological payoff):** `IndexingChain`, `DefaultIndexingChain`, per-field nested class; `DocInverter`, `DocInverterPerField`; `TermsHash`, `TermsHashPerField`; `FreqProxTermsWriter`, `FreqProxTermsWriterPerField`, `FreqProxPostingsArray`; `StoredFieldsConsumer`; `NormsConsumer`, `NormValuesWriter`.

**DocumentsWriter:** `DocumentsWriter`, `DocumentsWriterPerThread`, `DocumentsWriterFlushControl`, `DocumentsWriterPerThreadPool`, `ThreadState`, `FlushPolicy`, `FlushByRamOrCountsPolicy`. Modeled faithfully; run single-threaded.

**Exit:** build an in-memory segment end-to-end for one small document; inspect resulting `FreqProxPostingsArray` / `TermsHashPerField` state; flush; open via Phase 2 readers and confirm contents.

### 6.6 Phase 6 — Analyzer chain re-port (sessions 18–19)

- `TokenStream`, `Tokenizer`, `TokenFilter`, `Analyzer`, `AnalyzerWrapper` (abstract).
- `AttributeSource`, `Attribute`, `AttributeImpl`, `AttributeFactory`, `AttributeReflector` (`Class<?>` simulated with `std::type_index`).
- `CharTermAttribute`, `OffsetAttribute`, `TypeAttribute`, `PositionIncrementAttribute` (interface + `Impl` class each).
- `StandardAnalyzer`, `StandardTokenizer`, `StandardTokenizerImpl` (JFlex tables copied verbatim from `c-luindex/std_tokenizer_impl.c`), `LowerCaseFilter`, `CharacterUtils`.

**Exit:** tokenize Shakespeare corpus; token-stream dump (surface form, startOffset, endOffset, type, positionIncrement) is byte-identical to Java `StandardAnalyzer`'s dump.

### 6.7 Phase 7 — IndexWriter orchestration (sessions 20–21)

- `IndexWriter`, `IndexWriterConfig`, `LiveIndexWriterConfig`.
- `MergePolicy` abstract, `NoMergePolicy` (used by DaCapo), `TieredMergePolicy` stub; `MergeScheduler`, `SerialMergeScheduler`.
- `SegmentCommitInfo`, `ReadersAndUpdates`, `BufferedUpdatesStream` (scaffolding for deletes; no deletes actually run).
- `IndexFileDeleter`, `IndexFileNames`.
- `DirectoryReader.open(IndexWriter)` commit-visibility path.

**Exit:** `IndexWriter` can add, flush, commit, close. Directory has `segments_N`, `.si`, codec files. Reading back with cpp-lusearch (Phase 3 path) produces expected search results on a small corpus.

### 6.8 Phase 8 — cpp-luindex driver (session 22)

- `cpp-luindex/main.cpp`, `Luindex.cpp`: mirror DaCapo `Luindex.java` — directory walk of `dacapo-23.11-MR2-chopin/dat/luindex/`, per-document field setup (`contents` + `path` + `modified`), IndexWriterConfig matching DaCapo (`StandardAnalyzer`, `OpenMode.CREATE`, single-threaded).

**Exit:** `./cpp-luindex <output-dir>` produces a directory stock Java `DirectoryReader.open()` opens without error.

### 6.9 Phase 9 — Round-trip equivalence gate (session 23)

`test_cpp_luindex_equivalence.py`:
1. Run `dacapo-luindex.jar` on canonical corpus → `java_index/`.
2. Run `cpp-luindex` on same corpus → `cpp_index/`.
3. Open both with stock Java `DirectoryReader`; run cpp-lusearch query set; diff TopDocs (canonical doc identifier, not docID).
4. Open both with cpp-lusearch (Phase 3's Lucene-native path); diff TopDocs.

**Exit:** four-way equivalence — Java/Java ≡ Java/cpp ≡ cpp/Java ≡ cpp/cpp, per the rules in §7.3.

## 7. Validation strategy

Three validation levels run in parallel throughout the project.

### 7.1 Level 1 — Per-phase unit tests

Each phase ships with standalone C++ test binaries under `cpp-luindex/test_*` (matching cpp-lusearch Phase γ/δ's pattern). No external test framework; tiny inline fixtures; fast. `make test-cpp-lucene` runs all of them.

### 7.2 Level 2 — Java-corpus cross-validation

Checked-in golden fixtures in `cpp-common/lucene/test_fixtures/`:

- `tiny_index/` — 3 documents, 2 fields. Basic term/postings/stored/norm coverage.
- `multi_segment/` — 20 documents in 4 segments (`maxBufferedDocs=5`, `NoMergePolicy`). Multi-segment + `segments_N` coverage.
- `shakespeare_small/` — first 100 documents of the DaCapo corpus. Full-scale format coverage at small size.

A utility `FixtureBuilder.java` regenerates these on demand with fixed config; output is committed, not regenerated on each build.

**Phase 2:** cpp readers walk each fixture, dump to canonical text, diff bit-exact against Java-produced dumps (via `DumpAll.java`).

**Phase 4:** cpp writers reproduce each fixture; cpp readers dump; Java readers dump cpp's output; all three dumps agree semantically.

**Phase 6:** token-stream dump over the Shakespeare corpus; byte-identical against Java `StandardAnalyzer` (via `DumpTokens.java`).

### 7.3 Level 3 — Four-way round-trip equivalence gate (Phase 9)

| Writer | Reader | Validated in |
|---|---|---|
| Java luindex | Java lusearch | Reference |
| Java luindex | cpp-lusearch | Phase 3 gate |
| cpp-luindex | Java lusearch | Phase 7 partial gate + Phase 9 |
| cpp-luindex | cpp-lusearch | Phase 9 gate |

**Comparison rules:**
- Results matched by canonical doc identifier (field `path`), not docID.
- Top-K overlap at K=10 is 100% for 1-term queries with no ties near the boundary.
- For ties near the cutoff, tie-breaking reordering is permitted only when scores agree within 1e-6.
- Per-query BM25 scores agree within the tolerance calibrated in commit `89862ca` (c-luindex equivalence thresholds); retune against the new data once cpp-luindex output exists.

### 7.4 Allocation-fidelity tracking

Reuse `alloc_track.c` from c-luindex / c-lusearch (malloc/free interposition). After Phase 7 completes, run cpp-luindex on the Shakespeare corpus and record:
- Total allocations, split into class-instance vs. primitive-buffer.
- Class-instance allocations by class name (which classes are hot).
- Peak heap, allocation rate, average object lifetime.

Compare against c-luindex and Java luindex baselines. Feeds directly into the study's third-row data.

### 7.5 Failure triage

- **L1 failure:** single data-structure bug — fix in place.
- **L2 failure:** format drift — high-priority; this is the silent-correctness class of bug.
- **L3 failure after L1 + L2 pass:** analyzer divergence or scoring divergence; narrow to the failing component via the intermediate dumps.

## 8. Error handling

### 8.1 Exception hierarchy

```cpp
namespace lucene {
  class LuceneException : public std::runtime_error { ... };
  class IOException : public LuceneException { ... };
  class CorruptIndexException : public IOException { ... };
  class IndexFormatTooOldException : public IOException { ... };
  class IndexFormatTooNewException : public IOException { ... };
  class AlreadyClosedException : public LuceneException { ... };
  class IllegalStateException : public LuceneException { ... };
  class IllegalArgumentException : public LuceneException { ... };
}
```

### 8.2 Resource management

- Every class holding an `IndexInput` / `IndexOutput` / file handle is RAII; destructor closes. Explicit `close()` exists to match Java's API and to surface close-time errors; destructor's close is a safety net that logs-and-swallows (never throws through destructors).
- `CloseableThreadLocal` owners register/deregister with a single owner-keyed registry; destruction clears every thread's entry for that owner. Lock only at construction/destruction, not per-access.

### 8.3 Assertions

- Java `assert x : "msg"` → `LUCENE_ASSERT(x, "msg")` macro, on in debug, compiled out in release. Every Java assertion preserved verbatim — debugging FST/codec corruption without them would be miserable.
- Java `if (...) throw new IllegalStateException(...)` stays on in release.

### 8.4 Corruption

- Readers use `ChecksumIndexInput`; mismatch throws `CorruptIndexException` with Java-matching message formatting. Callers propagate; Phase 9 harness captures and reports.

## 9. Risks

Ordered by "most likely to ambush us":

1. **FST builder minimization bugs.** Single hardest component. `NodeHash` suffix-sharing is subtle; byte-for-byte divergence breaks every term lookup. *Mitigation:* FST read before FST write (Phase 2 before Phase 4); dedicated FST fuzz test round-tripping random term sets against Java-produced FSTs. Budget 3 extra sessions of slack for FST debugging.
2. **PackedInts format variants.** At least five encodings in use; silent corruption on misinterpretation. *Mitigation:* exhaustive Level 1 tests on every width at every format; Phase 2 fixture validates against Java-produced byte streams.
3. **CloseableThreadLocal lifecycle.** Wrong destruction ordering leaks slowly or use-after-frees on shutdown. *Mitigation:* single owner-keyed registry; test coverage for "last thread exits after owner destroyed" and "owner destroyed while threads active."
4. **ForUtil block decode correctness.** Hand-unrolled per bit width, generated by Python. Transliterate both the generator and the generated file. *Mitigation:* copy Lucene's `gen_ForUtil.py` verbatim to `cpp-common/lucene/codecs/lucene90/`; regenerate on demand; commit generated output.
5. **CompressingStoredFieldsFormat chunk framing.** Dirty-chunks/sticky-chunks optimization is intricate; getting it wrong silently corrupts stored fields. *Mitigation:* Level 2 multi-segment fixture exercises this thoroughly.
6. **NoMergePolicy isn't actually no-merge.** Commit machinery still runs; DaCapo's exact IndexWriterConfig matters. *Mitigation:* Phase 8 task 1 is "read DaCapo `Luindex.java` source and dump its IndexWriterConfig exactly"; mirror precisely.
7. **MMapDirectory divergence on macOS.** Page-fault latency and `madvise` semantics differ from Linux. *Mitigation:* default to `NIOFSDirectory` for both cpp-luindex and cpp-lusearch.
8. **Scope creep into unused IndexWriter features.** `updateDocument`, deletes, soft-deletes, concurrent merges all tempting. *Mitigation:* §3 scope lists them out; resist.
9. **cpp-lusearch Phase δ tests breaking during Phase 3.** Existing unit tests built against simplified format. *Mitigation:* update fixtures during Phase 3; keep simplified-format loader behind compile-time flag until Phase 9 passes, then delete.

## 10. Testing policy

- Every new `.cpp` file has at least one test binary. No dead classes.
- Phase N cannot be called done until Phase N's tests pass. Phase N+1 does not start until Phase N is done.
- Unit tests are standalone executables, no test framework dependency (matches cpp-lusearch pattern).
- Pytest harness (`test_cpp_luindex_equivalence.py`, updated `test_lusearch_equivalence.py`) drives Phase 3 and Phase 9 cross-validation.
- Makefile targets: `make test-cpp-lucene` (Level 1), `make test-cpp-lucene-fixtures` (Level 2), `make test-cpp-lucene-gate` (Level 3 — slow, explicit invocation only).

## 11. Open non-blocking items

Confirm during implementation; none block Phase 1.

- **Default `Directory` impl.** Recommending `NIOFSDirectory` (§9 risk 7).
- **LZ4 vs. Deflate selection rule** in stored-field chunks. Confirm against Lucene source in Phase 4.
- **FST outputs type.** Recommending `ByteSequenceOutputs` only; confirm no other subclasses surface in DaCapo luindex's workload.
- **CI integration.** Phase 9 gate is slow (launches Java). Decide local-only vs. CI-gated.
