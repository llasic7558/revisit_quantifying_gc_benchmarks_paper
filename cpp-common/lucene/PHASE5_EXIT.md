# Phase 5 Exit Summary

**Status:** green. All Phase 5 unit + integration tests pass; Phase 1+2+3+4 still green. Total ctest: **74/74**.

Implementation plan: `docs/superpowers/plans/2026-04-26-cpp-luindex-phase-5-indexing-chain.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.5

## Goal

Port Apache Lucene 9.7.0's `Document`/`Field` API + `IndexingChain` orchestrator + `DocumentsWriter` per-thread machinery to C++17 so cpp code can drive document indexing through the same class graph Java does — modeled faithfully but executed single-threaded.

The Phase 4 round-trip integration test drove writers manually in sequence; Phase 5 turns that orchestration into the same machinery Java uses. The Phase 5 exit test (`test_documents_writer_flush`) re-runs the Phase 4 verification half against an index built via `DocumentsWriter::updateDocument` + `flushAllThreads()`.

## Scope delivered (Tasks 1-21)

| Task | Artifact | Commit |
|------|---------|--------|
| 1 | `index/IndexableField.hpp`, `document/FieldType.{hpp,cpp}` — abstract field interfaces + mutable bag with `freeze()` | 118b4e0 |
| 2 | `document/{Field,StoredField,TextField,StringField}.{hpp,cpp}` — concrete IndexableField subclasses | 2d7f4fb |
| 3 | `document/Document.{hpp,cpp}` — list-of-shared_ptr<IndexableField> container | e706a55 |
| 4 | `analysis/{Analyzer,TokenStream,WhitespaceAnalyzer}.{hpp,cpp}` — Phase 5 analyzer stub (split-on-whitespace + lowercase). **Phase 6 swaps in StandardAnalyzer.** | d084e5c |
| 5+6 | `index/{ParallelPostingsArray,FreqProxPostingsArray}.{hpp,cpp}` — per-term arrays grow-by-doubling | 69cb025 |
| 7 | `index/{TermsHash,TermsHashPerField,ByteSliceReader}.{hpp,cpp}` + extended `util/{Byte,Int}BlockPool` with slice helpers (`allocSlice`, `LEVEL_SIZE_ARRAY`, `NEXT_LEVEL_ARRAY`, `FIRST_LEVEL_SIZE`) | 6a3a511 |
| 8 | `index/{FreqProxTermsWriter,FreqProxTermsWriterPerField}.{hpp,cpp}` — concrete TermsHash family, slice-byte encoding for postings | aae1c6c |
| 9 | `index/FreqProxFields.{hpp,cpp}` — implements Phase 2's `Fields` over in-memory FreqProx state; bridge to `Lucene90BlockTreeTermsWriter` | 639f585 |
| 10 | `index/{NormValuesWriter,StoredFieldsConsumer}.{hpp,cpp}` — per-doc accumulators bridging Phase 4 writers | 612502f |
| 11 | **SUPERSEDED** — Lucene 9.7 inlined `DocInverter` into `IndexingChain.PerField`. No separate file. | (no commit) |
| 12 | `index/{LiveIndexWriterConfig,IndexWriterConfig}.{hpp,cpp}` — minimal config bag (maxBufferedDocs, RAMBufferSizeMB, Codec, Analyzer, OpenMode) | 6515064 |
| 13 | `index/IndexingChain.{hpp,cpp}` — orchestrator + inner `PerField` struct (with token-loop inversion). **~1500 Java lines, biggest in Phase 5.** | 2f14d4e |
| 14 | `test_indexing_chain_one_doc_main.cpp` — drives one doc through the chain, inspects FreqProxPostingsArray + prox stream bytes. 22 assertions. | befb749 |
| 15+16 | `index/{ThreadState,DocumentsWriterPerThreadPool,FlushPolicy,FlushByRamOrCountsPolicy}.{hpp,cpp}` — single-ThreadState pool + flush decision API | 4ec6ba8 |
| 17 | `index/DocumentsWriterPerThread.{hpp,cpp}` — wraps IndexingChain with per-DWPT SegmentInfo + flush. Returns FlushedSegment metadata. | 9438964 |
| 18+19 | `index/{DocumentsWriterFlushControl,DocumentsWriter}.{hpp,cpp}` — RAM/doc accounting + top-level addDocument entry point | e803994 |
| 20 | `test_documents_writer_flush_main.cpp` — **Phase 5 exit gate.** Drives 5 docs via `DocumentsWriter::updateDocument`, flushes, opens via Phase 2 readers + Phase 3 `cpplusearch::DirectoryReader`, asserts every term/posting/stored field/norm matches input. | 57c7c22 |
| 21 | This `PHASE5_EXIT.md` + `make test-cpp-lucene-phase5` umbrella target | (this commit) |

## Tests passing

`make test-cpp-lucene-phase5` builds and runs the Phase 5 unit/integration tests:

- `cpp_common_lucene_field_type`
- `cpp_common_lucene_document` (Field family)
- `cpp_common_lucene_document_container`
- `cpp_common_lucene_whitespace_analyzer`
- `cpp_common_lucene_freq_prox_postings_array`
- `cpp_common_lucene_terms_hash_per_field`
- `cpp_common_lucene_freq_prox_terms_writer`
- `cpp_common_lucene_freq_prox_fields`
- `cpp_common_lucene_indexing_chain_one_doc`
- `cpp_common_lucene_documents_writer_flush` — **the integration gate**

Full `ctest -R '^cpp_(common_lucene|lusearch)_'` reports **74/74** across Phases 1+2+3+4+5.

## Phase 5 exit criterion (per design spec §6.5)

1. **Phase 1+2+3+4 unit tests still pass** — yes. 64 pre-existing tests green.
2. **All Phase 5 unit tests pass** — yes. 8 unit tests + 2 integration tests = 10 green (one less than the planned 11 because `DocInverter` was superseded — Lucene 9.7 inlined it into IndexingChain).
3. **`test_indexing_chain_one_doc` green** — drives one document through the chain; 22/22 assertions pass on `FreqProxPostingsArray` state, term frequencies, position encoding.
4. **`test_documents_writer_flush` green (THE EXIT GATE)** — `DocumentsWriter::updateDocument` for 5 docs → `flushAllThreads()` → segments_1 written → opened via `cpplusearch::DirectoryReader::open()` → 20 assertions on stored fields, terms, postings, norms.

## Bugs fixed during exit (folded into Task 20 commit)

- **Field.cpp (Task 2):** `Field::tokenStream()` was a `throw` stub. Implemented a `StringTokenStream` so non-tokenized `StringField` produces a single-term stream — `IndexingChain` requires this to invert StringField fields.
- **DocumentsWriterPerThread.cpp (Task 17):** Used `IOContext(Context::FLUSH)` (forbidden by the constructor); replaced with `IOContext(FlushInfo)`. Also missing: the `.si` file was never written — added `Lucene90SegmentInfoFormat::write()` at the end of `flush()`.
- **StoredFieldsConsumer.cpp (Task 10):** `startDocument()` never updated `lastDoc_`, so `finish()` saw `lastDoc_=-1` and gap-filled empty docs (causing wrong docBase). Fixed by setting `lastDoc_ = docID` in `startDocument()`. Also corrected codec format name to match what `Lucene95Codec` reader expects.

## Known follow-ups / deferred

- **WhitespaceAnalyzer is a stub.** Phase 6 ports `StandardAnalyzer` + the AttributeSource attribute-source machinery.
- **No deletes** (`DocumentsWriterDeleteQueue` / `BufferedUpdates` skipped — Phase 7+).
- **Single-segment indexing only** in the exit test. The DocumentsWriter machinery supports multi-segment via `flushAllThreads`, but Phase 5's test only exercises one segment. Phase 7 (`IndexWriter`) drives multi-segment.
- **No `IndexWriter` user-facing API yet.** Phase 5 exposes `DocumentsWriter::updateDocument`. Phase 7 wraps this with `IndexWriter::addDocument`, segment merging, commit/rollback semantics.
- **Multi-threaded indexing not validated.** The `ThreadState` / `DocumentsWriterPerThreadPool` / `DocumentsWriterFlushControl` skeleton is faithful to Java's structure but execution is single-threaded throughout (per spec §6.5 simplification).
- **`DocInverter` is superseded** in Lucene 9.7 — token-loop inversion lives inside `IndexingChain.PerField::invert()`. The plan listed it as Task 11 generically; no separate file ships.
- **`processField` only honors string-valued indexed fields.** Numeric/bytes-valued indexed fields throw `runtime_error`. DaCapo doesn't use them.
- **Norms encoding** uses SmallFloat-style byte packing. Verified compatible with Phase 2 read-side via the exit gate's `numDocs == 5` + per-doc norm round-trip.

## Phase 6 starting point

With Phase 5 complete, the cpp port has both halves of every codec90 file format AND the indexing chain that drives them. Phase 6 (per design spec §6.6) adds:

- `analysis/StandardAnalyzer.{hpp,cpp}` + `StandardTokenizer` (JFlex tables copied verbatim from `c-luindex/std_tokenizer_impl.c`).
- `analysis/AttributeSource`, `Attribute`, `AttributeImpl`, `AttributeFactory` — the full attribute-source machinery (`Class<?>` simulated with `std::type_index`).
- Concrete attributes: `CharTermAttribute`, `OffsetAttribute`, `TypeAttribute`, `PositionIncrementAttribute`.
- `LowerCaseFilter`, `CharacterUtils`.

After Phase 6, swap `WhitespaceAnalyzer` for `StandardAnalyzer` in the exit gate to confirm the IndexingChain works with the real DaCapo analyzer.

## Files added (Phase 5)

```
cpp-common/lucene/index/IndexableField.hpp                    (T1)
cpp-common/lucene/document/FieldType.{hpp,cpp}                (T1)
cpp-common/lucene/document/Field.{hpp,cpp}                    (T2)
cpp-common/lucene/document/StoredField.{hpp,cpp}              (T2)
cpp-common/lucene/document/TextField.{hpp,cpp}                (T2)
cpp-common/lucene/document/StringField.{hpp,cpp}              (T2)
cpp-common/lucene/document/Document.{hpp,cpp}                 (T3)
cpp-common/lucene/analysis/Analyzer.{hpp,cpp}                 (T4)
cpp-common/lucene/analysis/TokenStream.{hpp,cpp}              (T4)
cpp-common/lucene/analysis/WhitespaceAnalyzer.{hpp,cpp}       (T4)
cpp-common/lucene/index/ParallelPostingsArray.{hpp,cpp}       (T5)
cpp-common/lucene/index/FreqProxPostingsArray.{hpp,cpp}       (T6)
cpp-common/lucene/index/FieldInvertState.hpp                  (T7)
cpp-common/lucene/index/TermsHash.{hpp,cpp}                   (T7)
cpp-common/lucene/index/TermsHashPerField.{hpp,cpp}           (T7)
cpp-common/lucene/index/ByteSliceReader.{hpp,cpp}             (T7)
cpp-common/lucene/index/FreqProxTermsWriter.{hpp,cpp}         (T8)
cpp-common/lucene/index/FreqProxTermsWriterPerField.{hpp,cpp} (T8)
cpp-common/lucene/index/FreqProxFields.{hpp,cpp}              (T9)
cpp-common/lucene/index/NormValuesWriter.{hpp,cpp}            (T10)
cpp-common/lucene/index/StoredFieldsConsumer.{hpp,cpp}        (T10)
cpp-common/lucene/index/LiveIndexWriterConfig.{hpp,cpp}       (T12)
cpp-common/lucene/index/IndexWriterConfig.{hpp,cpp}           (T12)
cpp-common/lucene/index/IndexingChain.{hpp,cpp}               (T13)
cpp-common/lucene/index/ThreadState.{hpp,cpp}                 (T15)
cpp-common/lucene/index/DocumentsWriterPerThreadPool.{hpp,cpp}(T15)
cpp-common/lucene/index/FlushPolicy.{hpp,cpp}                 (T16)
cpp-common/lucene/index/FlushByRamOrCountsPolicy.{hpp,cpp}    (T16)
cpp-common/lucene/index/DocumentsWriterPerThread.{hpp,cpp}    (T17)
cpp-common/lucene/index/DocumentsWriterFlushControl.{hpp,cpp} (T18)
cpp-common/lucene/index/DocumentsWriter.{hpp,cpp}             (T19)
```

Modified:
- `cpp-common/lucene/util/ByteBlockPool.{hpp,cpp}` — added slice machinery (`allocSlice`, `LEVEL_SIZE_ARRAY`, `NEXT_LEVEL_ARRAY`, `FIRST_LEVEL_SIZE`, `reset(bool, bool)`)
- `cpp-common/lucene/util/IntBlockPool.{hpp,cpp}` — added `reset(bool, bool)`
- `cpp-common/lucene/index/FieldInfos.{hpp,cpp}` — extended `Builder` to support per-segment field-number assignment

Tests added:
```
test_field_type_main.cpp
test_document_main.cpp                         (Field subclasses)
test_document_container_main.cpp               (Document)
test_whitespace_analyzer_main.cpp
test_freq_prox_postings_array_main.cpp
test_terms_hash_per_field_main.cpp
test_freq_prox_terms_writer_main.cpp
test_freq_prox_fields_main.cpp
test_indexing_chain_one_doc_main.cpp
test_documents_writer_flush_main.cpp           (PHASE 5 EXIT GATE)
```

## Commit history (Phase 5)

```
57c7c22 cpp-common/lucene: test_documents_writer_flush — Phase 5 exit gate (Phase 5 Task 20)
e803994 cpp-common/lucene/index: DocumentsWriterFlushControl + DocumentsWriter (Phase 5 Tasks 18-19)
9438964 cpp-common/lucene/index: DocumentsWriterPerThread (Phase 5 Task 17)
4ec6ba8 cpp-common/lucene/index: ThreadState + DWPTPool + FlushPolicy (Phase 5 Tasks 15-16)
befb749 cpp-common/lucene: test_indexing_chain_one_doc (Phase 5 Task 14)
2f14d4e cpp-common/lucene/index: IndexingChain (Phase 5 Task 13)
6515064 cpp-common/lucene/index: LiveIndexWriterConfig + IndexWriterConfig (Phase 5 Task 12)
612502f cpp-common/lucene/index: NormValuesWriter + StoredFieldsConsumer (Phase 5 Task 10)
639f585 cpp-common/lucene/index: FreqProxFields adapter (Phase 5 Task 9)
aae1c6c cpp-common/lucene/index: FreqProxTermsWriter + FreqProxTermsWriterPerField (Phase 5 Task 8)
6a3a511 cpp-common/lucene/index: TermsHash + TermsHashPerField + ByteSliceReader (Phase 5 Task 7)
69cb025 cpp-common/lucene/index: ParallelPostingsArray + FreqProxPostingsArray (Phase 5 Tasks 5-6)
d084e5c cpp-common/lucene/analysis: WhitespaceAnalyzer + TokenStream stub (Phase 5 Task 4)
e706a55 cpp-common/lucene/document: Document container (Phase 5 Task 3)
2d7f4fb cpp-common/lucene/document: Field + StoredField + TextField + StringField (Phase 5 Task 2)
118b4e0 cpp-common/lucene/document: IndexableField + FieldType (Phase 5 Task 1)
```

Plus the planning commit: `dd2ffe6 plan(cpp-luindex-phase-5): IndexingChain + DocumentsWriter`.
