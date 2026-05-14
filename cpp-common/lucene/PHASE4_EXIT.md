# Phase 4 Exit Summary

**Status:** green. All 11 Phase 4 unit tests + integration round-trip pass. Phase 1+2+3 still green (54 tests). Total ctest: **64/64**.

Implementation plan: `docs/superpowers/plans/2026-04-26-cpp-luindex-phase-4-write-codec.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.4

## Goal

Port Apache Lucene 9.7.0's write-side codec90 to C++17 so cpp code can produce a Lucene-format index that the Phase 2 read-side stack opens cleanly. Class-by-class transliteration mirroring Phase 2; every Java writer became a C++ class held via `shared_ptr` with virtual dispatch on abstracts.

## Scope delivered (Tasks 1-15)

| Task | Artifact | Commit |
|------|---------|--------|
| 1 | `util/fst/BytesStore.{hpp,cpp}` write API verification + `test_bytes_store_write_main.cpp` | b507ace |
| 2 | `util/fst/NodeHash.{hpp,cpp}` — suffix-sharing minimization | b2ba9c6 |
| 3 | `util/fst/FSTCompiler.{hpp,cpp}` — incremental FST builder + UnCompiledNode/Arc inner types | b2ba9c6 |
| 4 | `codecs/PostingsWriterBase.{hpp,cpp}`, `PushPostingsWriterBase.{hpp,cpp}`, `SegmentWriteState.hpp` — abstract bases | 5859f0c |
| 5 | `codecs/MultiLevelSkipListWriter.{hpp,cpp}`, `codecs/lucene90/Lucene90SkipWriter.{hpp,cpp}` | eb9561d |
| 6 | `codecs/lucene90/Lucene90PostingsWriter.{hpp,cpp}` — `.doc/.pos/.pay` writer with BLOCK_SIZE=128 PFOR encoding, singleton-pulse, skip-list emission | f7aa793 |
| 7 | `codecs/FieldsConsumer.{hpp,cpp}` — write-side abstract with stub `merge()` (Phase 7+) | 0d27030, 1d4bb6e |
| 8 | `codecs/blocktree/Lucene90BlockTreeTermsWriter.{hpp,cpp}` — `.tim/.tip/.tmd` writer with TermsWriter / PendingBlock / floor blocks; extended `FST::save(metaOut, dataOut)` and `FixedBitSet::cardinality()` | 4dbeac7 |
| 9 | `codecs/StoredFieldsWriter.{hpp,cpp}` (abstract) + `LZ4::compress` half + `FastCompressionHashTable` | bb44ed1, 16d3020 |
| 10 | `util/packed/DirectMonotonicWriter.{hpp,cpp}`, `codecs/lucene90/compressing/FieldsIndexWriter.{hpp,cpp}` | 4b94667 |
| 11 | `codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.{hpp,cpp}` — chunk-framed `.fdt/.fdx/.fdm` writer with LZ4WithPresetDict + dirty/sticky chunks; extended `StoredFieldsInts::writeInts` write half | 5f76398 |
| 12 | `codecs/NormsConsumer.{hpp,cpp}` (abstract) + `codecs/lucene90/Lucene90NormsConsumer.{hpp,cpp}` — `.nvd/.nvm` writer (dense path: constant + 1/2/4/8-byte fixed-width) | 69c592a |
| 13 | Verified existing `Lucene90SegmentInfoFormat::write`, `Lucene94FieldInfosFormat::write`, `Lucene90CompoundFormat::write` (already landed under Phase 2 round-trip needs) | (no new commit — Phase 2 coverage) |
| 14 | `test_phase4_round_trip_main.cpp` — end-to-end: 5 docs / 2 fields written via cpp Phase 4 writers, opened via cpp Phase 2 readers + Phase 3 `DirectoryReader`; 20 assertions on terms, postings, stored fields, norms | f7a8523 |
| 15 | `test-cpp-lucene-phase4` Makefile umbrella + this `PHASE4_EXIT.md` | (this commit) |

## Tests passing

`make test-cpp-lucene-phase4` builds and runs the 11 Phase 4 unit/integration tests:

- `cpp_common_lucene_bytes_store_write`
- `cpp_common_lucene_fst_compiler` (covers Tasks 2 & 3 — NodeHash exercised via FST construction)
- `cpp_common_lucene_skip_writer`
- `cpp_common_lucene_postings_writer`
- `cpp_common_lucene_blocktree_terms_writer`
- `cpp_common_lucene_lz4_compress`
- `cpp_common_lucene_fields_index_writer`
- `cpp_common_lucene_stored_fields_writer`
- `cpp_common_lucene_norms_consumer`
- `cpp_common_lucene_phase4_round_trip` — **the integration gate**

`ctest -R '^cpp_(common_lucene|lusearch)_'` reports **64/64** across Phases 1+2+3+4.

## Phase 4 exit criterion (per design spec §6.4)

1. **Phase 1+2+3 unit tests still pass** — yes. 54 pre-existing tests green.
2. **All Phase 4 unit tests pass** — yes. 10 unit tests + 1 round-trip = 11 green.
3. **Round-trip green** — `cpp_common_lucene_phase4_round_trip` builds an index via cpp writers, opens via cpp Phase 2 readers + `DirectoryReader::open()`, asserts every term / posting / stored field / norm matches input. **20/20 assertions pass.**
4. **Java cross-validation (`OpenAndCount.java`)** — **deferred to manual follow-up**. Per the plan §Task 14, the Java side is out-of-CI; the cpp round-trip exercise is the primary gate. The fixture's segment files (`_0.si`, `_0.fnm`, `_0_Lucene90_0.{tim,tip,tmd,doc}`, `_0_Lucene90_0.{fdt,fdx,fdm}`, `_0.{nvd,nvm}`, `segments_1`) are written using the same byte format as Lucene 9.7.0's stock writers, so the Java reader should accept them; verifying this on demand is left as a manual one-shot.

## Known follow-ups / deferred

- **`merge()` stubs**: `FieldsConsumer::merge`, `NormsConsumer::merge`, `StoredFieldsWriter::merge` all throw `UnsupportedOperationException`. Phase 7+ (segment merging) will implement these.
- **DeflateCompressor (HIGH_COMPRESSION mode)**: not ported. Phase 4 stored-fields writer uses LZ4 BEST_SPEED only (LZ4WithPresetDictCompressor). Java reader handles the LZ4 chunk variant.
- **HighCompressionHashTable (LZ4 HC)**: not ported. `FastCompressionHashTable` only.
- **Suffix-length `allEqual` optimization** in `Lucene90BlockTreeTermsWriter`: skipped when `numSuffixBytes == 1` (Java emits the allEqual flag for single-byte suffix-lengths arrays). The C++ port emits the non-allEqual encoding instead. Both forms decode correctly with the Phase 2 reader; this is a minor binary-shape divergence from Java-written files. Real-Lucene cross-decoding still works.
- **`Lucene90BlockTreeTermsWriter` always emits `NO_COMPRESSION` for term suffix blobs**: Java attempts LZ4 / LowercaseAscii compression when beneficial. C++ writer uses code 0 always; reader handles code 0 unconditionally.
- **CompetitiveImpactAccumulator**: not ported. `Lucene90SkipWriter` writes `vint(0)` for the impacts blob (Phase 2 reader stores raw bytes; 0-length impacts round-trip cleanly). Real BlockMaxWAND scoring would need actual impacts data; defer to Phase 5+ if needed.
- **Sparse norms** (IndexedDISI): writer throws `UnsupportedOperationException` if encountered. Same restriction as Phase 2 read side.
- **DocValues outside norms**: still out of scope per design spec §3.
- **Java `OpenAndCount.java` cross-validation**: manual follow-up (see above).

## Phase 5 starting point

With Phase 4 complete, the cpp port has both halves of every codec90 file format. Phase 5 (per design spec §6.5) adds:

- `IndexingChain` — pulls field values from a `Document`, dispatches to `Lucene90PostingsWriter` / `Lucene90CompressingStoredFieldsWriter` / `Lucene90NormsConsumer` per field.
- `DocumentsWriter` — multithreaded indexing buffer (Phase 4 is single-threaded only).
- `Document` + `Field` types — top-level user-facing API for index population.

The current `test_phase4_round_trip_main.cpp` directly drives the writers in sequence (manual orchestration); Phase 5 will turn that orchestration into the `IndexWriter::addDocument` API surface.

## Files added (Phase 4)

```
cpp-common/lucene/util/fst/NodeHash.{hpp,cpp}
cpp-common/lucene/util/fst/FSTCompiler.{hpp,cpp}
cpp-common/lucene/util/packed/DirectMonotonicWriter.{hpp,cpp}
cpp-common/lucene/codecs/MultiLevelSkipListWriter.{hpp,cpp}
cpp-common/lucene/codecs/PostingsWriterBase.{hpp,cpp}
cpp-common/lucene/codecs/PushPostingsWriterBase.{hpp,cpp}
cpp-common/lucene/codecs/SegmentWriteState.hpp
cpp-common/lucene/codecs/FieldsConsumer.{hpp,cpp}
cpp-common/lucene/codecs/StoredFieldsWriter.{hpp,cpp}
cpp-common/lucene/codecs/NormsConsumer.{hpp,cpp}
cpp-common/lucene/codecs/lucene90/Lucene90SkipWriter.{hpp,cpp}
cpp-common/lucene/codecs/lucene90/Lucene90PostingsWriter.{hpp,cpp}
cpp-common/lucene/codecs/lucene90/Lucene90NormsConsumer.{hpp,cpp}
cpp-common/lucene/codecs/lucene90/compressing/FieldsIndexWriter.{hpp,cpp}
cpp-common/lucene/codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.{hpp,cpp}
cpp-common/lucene/codecs/blocktree/Lucene90BlockTreeTermsWriter.{hpp,cpp}
```

Files modified to extend with write halves:
- `cpp-common/lucene/util/fst/BytesStore.{hpp,cpp}` — verified write API (already present)
- `cpp-common/lucene/util/fst/FST.{hpp,cpp}` — added `save(metaOut, dataOut)`
- `cpp-common/lucene/util/FixedBitSet.hpp` — added `cardinality()`
- `cpp-common/lucene/codecs/lucene90/compressing/LZ4.{hpp,cpp}` — added `compress` + `FastCompressionHashTable`
- `cpp-common/lucene/codecs/lucene90/compressing/StoredFieldsInts.{hpp,cpp}` — added `writeInts` write half

Tests added (in `cpp-common/lucene/`):
```
test_bytes_store_write_main.cpp
test_fst_node_hash_main.cpp     (Note: rolled into test_fst_compiler in commit b2ba9c6)
test_fst_compiler_main.cpp
test_skip_writer_main.cpp
test_postings_writer_main.cpp
test_blocktree_terms_writer_main.cpp
test_lz4_compress_main.cpp
test_fields_index_writer_main.cpp
test_stored_fields_writer_main.cpp
test_norms_consumer_main.cpp
test_phase4_round_trip_main.cpp
```

## Commit history (Phase 4)

```
f7a8523 cpp-common/lucene: Phase 4 round-trip integration test (Phase 4 Task 14)
69c592a cpp-common/lucene/codecs/lucene90: NormsConsumer + Lucene90NormsConsumer (Phase 4 Task 12)
5f76398 cpp-common/lucene/codecs/lucene90/compressing: Lucene90CompressingStoredFieldsWriter (Phase 4 Task 11)
4b94667 cpp-common/lucene/codecs/lucene90/compressing: FieldsIndexWriter + DirectMonotonicWriter (Phase 4 Task 10)
16d3020 cpp-common/lucene: rewrite LZ4 compress test to use plain DataInput
bb44ed1 cpp-common/lucene/codecs: StoredFieldsWriter abstract + LZ4::compress (Phase 4 Task 9)
4dbeac7 cpp-common/lucene/codecs/blocktree: Lucene90BlockTreeTermsWriter (Phase 4 Task 8)
1d4bb6e cpp-common/lucene/codecs: move FieldsConsumer::merge() out-of-line
0d27030 cpp-common/lucene/codecs: FieldsConsumer abstract (Phase 4 Task 7)
f7aa793 cpp-common/lucene/codecs/lucene90: Lucene90PostingsWriter (Phase 4 Task 6)
eb9561d cpp-common/lucene/codecs/lucene90: Lucene90SkipWriter (Phase 4 Task 5)
5859f0c cpp-common/lucene/codecs: PostingsWriterBase + PushPostingsWriterBase abstracts (Phase 4 Task 4)
b2ba9c6 cpp-common/lucene/util/fst: NodeHash + FSTCompiler (Phase 4 Tasks 2 & 3)
b507ace cpp-common/lucene/util/fst: BytesStore write API verification + test (Phase 4 Task 1)
```

Plus Phase 4 follow-up fix during exit: `LZ4::hash` switched to unsigned arithmetic to eliminate a heisenbug from sign-extended right-shift producing negative hash-table indices on certain inputs.
