# Phase 7 Exit Summary

**Status:** green. Phase 7 round-trip exit gate confirmed multi-segment IndexWriter → cpp-lusearch readback works end-to-end. Total ctest: **85/85**.

Implementation plan: `docs/superpowers/plans/2026-04-26-cpp-luindex-phase-7-index-writer.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.7

## Goal

Port Apache Lucene 9.7.0's `IndexWriter` user-facing API + minimal merge/deletion scaffolding so cpp code can `addDocument` / `commit` / `close` to produce a valid Lucene index, with cpp-lusearch (Phase 3) reading it back correctly. Heavy simplification of Java's 6559-line IndexWriter: only addDocument + commit + close paths are exercised; deletes throw, merges are no-ops via `NoMergePolicy`.

## Scope delivered (Tasks 1-7)

| Task | Artifact | Commit |
|------|---------|--------|
| 1+2 | `index/{MergePolicy,NoMergePolicy,MergeScheduler,SerialMergeScheduler}.{hpp,cpp}` — abstracts + concrete no-op implementations | 9f39229 |
| 3 | `index/IndexFileDeleter.{hpp,cpp}` — refcount-based file tracking + checkpoint cleanup of orphaned codec files | f356e3c |
| 4 | extended `index/{LiveIndexWriterConfig,IndexWriterConfig}.{hpp,cpp}` with Phase 7 settings (mergePolicy, mergeScheduler, useCompoundFile, commitOnClose) | 9f2826c |
| 5 | `index/IndexWriter.{hpp,cpp}` — addDocument + commit + close. ~300 cpp lines from 6559 Java. Smoke test exercises 3-doc write → commit → close, asserts 13 expected segment files | c2c4f6b |
| 6 | `cpp-lusearch/DirectoryReader::open(IndexWriter&)` overload + `test_index_writer_round_trip_main.cpp` — **EXIT GATE.** Multi-segment write (2 commits → 5 docs across `_0.*` + `_1.*`); cpp-lusearch readback; 22 assertions all pass | 0c249c8 |
| 7 | This PHASE7_EXIT.md + `make test-cpp-lucene-phase7` umbrella target | (this commit) |

## Tests passing

`make test-cpp-lucene-phase7` builds and runs:

- `cpp_common_lucene_no_merge_policy`
- `cpp_common_lucene_index_file_deleter`
- `cpp_common_lucene_index_writer_smoke`
- `cpp_common_lucene_index_writer_round_trip` — **EXIT GATE**

Full `ctest -R '^cpp_(common_lucene|lusearch)_'` reports **85/85** across Phases 1+2+3+4+5+6+7.

## Phase 7 exit criterion (per design spec §6.7)

1. **Phase 1+2+3+4+5+6 unit tests still pass** — yes. 81 pre-existing tests green.
2. **All Phase 7 unit tests pass** — yes. 4 new tests green.
3. **`test_index_writer_round_trip` green (EXIT GATE)** — IndexWriter::addDocument over 2 commits, multi-segment on disk, cpp-lusearch::DirectoryReader reads back all 5 docs / all stored fields / all terms in `contents` / both segments' norms.
4. **Multi-segment commit works** — second `commit()` after more docs produces `_1.*` segment files alongside `_0.*`; new `segments_2` references both; old `segments_1` is deleted by IndexFileDeleter.

## Bugs surfaced + fixed during the exit-gate run

- **`IndexWriter::commit()` orphan accumulation** — every commit incRef'd the new `segments_N` file but never decRef'd the previous one. Each commit grew the refcount table by one stale entry. Fix: added `lastCommittedSegmentsFile_` field; commit decRefs it before incRef-ing the new one.
- **`DocumentsWriter::flushAllThreads()` double-flush** — the method drained DWPTs but never cleared `state->dwpt = nullptr`. A second `commit()` saw the same DWPT non-null and re-flushed it, hitting `SegmentInfo::setMaxDoc`'s "already set" assertion. Fix: clear the ThreadState's dwpt after each drain.
- **IndexFileDeleter directory-scan-and-incRef step** (caught earlier in Task 5): Phase 4 codec writers (`Lucene94FieldInfosFormat`, `Lucene90PostingsWriter`, `Lucene90CompressingStoredFieldsWriter`, `Lucene90NormsConsumer`) don't call `SegmentInfo::addFile()`. The deleter's `incRef(SegmentInfos)` therefore only refs `_N.si`. Without a directory-scan-and-incRef pass, the next `checkpoint()` would delete every other codec file. Fix: after each flush, IndexWriter scans the directory for codec-pattern files and explicitly incRefs them before checkpoint.

## Known follow-ups / deferred

- **No deletes.** `deleteDocuments`, `updateDocument(Term, Document)`, `softUpdateDocument` all throw `UnsupportedOperationException`. DaCapo never deletes. Phase 8+ if needed.
- **No merges.** `forceMerge`, `forceMergeDeletes`, `maybeMerge` are no-ops because `NoMergePolicy` always returns null. With multiple commits, the directory accumulates segments — fine for DaCapo (one commit) and for the round-trip test (2 commits), but production scale would need a merge policy.
- **No NRT.** `getReader()` not implemented. `DirectoryReader::open(IndexWriter&)` is a thin wrapper around commit + open(directory).
- **OpenMode::CREATE only.** `APPEND` and `CREATE_OR_APPEND` throw. DaCapo always creates fresh.
- **Single-threaded.** Synchronized blocks omitted.
- **No 2-phase commit.** `prepareCommit()` is an alias for `commit()`.
- **No IndexCommit history.** Only the latest `segments_N` is kept; older are deleted. No deletion-policy plug-in (Java's `IndexDeletionPolicy` chooses which commits to retain).
- **`SegmentInfo::files()` only contains `_N.si`** — Phase 4 codec writers don't register the codec files via `addFile()`. IndexWriter compensates by directory-scanning before checkpoint. A cleaner fix would be to plumb file registration through the codec writers in Phase 4; deferred.

## Phase 8 starting point (per design spec §6.8)

With Phase 7 complete, the cpp port has the full IndexWriter pipeline that DaCapo's `Luindex.java` invokes. Phase 8 builds the cpp-luindex driver:

- `cpp-luindex/main.cpp` + `Luindex.cpp` — mirror DaCapo's `Luindex.java`:
  - Walk `dacapo-23.11-MR2-chopin/dat/luindex/`
  - Per-file: open as `Document`, set `path` (StringField), `contents` (TextField), `modified` (StoredField long).
  - `IndexWriterConfig` matching DaCapo: `StandardAnalyzer`, `OpenMode::CREATE`, single-threaded.
- Phase 8 exit: `./cpp-luindex <output-dir>` produces a directory that stock Java `DirectoryReader.open()` can open.

After Phase 8, **Phase 9** runs the four-way round-trip equivalence gate (Java/Java ≡ Java/cpp ≡ cpp/Java ≡ cpp/cpp) on the canonical DaCapo corpus.

## Files added (Phase 7)

```
cpp-common/lucene/index/MergePolicy.{hpp,cpp}                (T1)
cpp-common/lucene/index/NoMergePolicy.{hpp,cpp}              (T1)
cpp-common/lucene/index/MergeScheduler.{hpp,cpp}             (T2)
cpp-common/lucene/index/SerialMergeScheduler.{hpp,cpp}       (T2)
cpp-common/lucene/index/IndexFileDeleter.{hpp,cpp}           (T3)
cpp-common/lucene/index/IndexWriter.{hpp,cpp}                (T5)
```

Modified:
- `cpp-common/lucene/index/{LiveIndexWriterConfig,IndexWriterConfig}.{hpp,cpp}` (Phase 5 → extended in T4)
- `cpp-lusearch/DirectoryReader.{hpp,cpp}` — added `open(IndexWriter&)` overload (T6)
- `cpp-common/lucene/index/DocumentsWriter.cpp` — fixed `flushAllThreads` to clear ThreadState's dwpt (T6 bugfix)

Tests added:
```
test_no_merge_policy_main.cpp
test_index_file_deleter_main.cpp
test_index_writer_smoke_main.cpp
test_index_writer_round_trip_main.cpp        (EXIT GATE)
```

## Commit history (Phase 7)

```
0c249c8 cpp-common/lucene + cpp-lusearch: IndexWriter round-trip exit gate (Phase 7 Task 6)
c2c4f6b cpp-common/lucene/index: IndexWriter (Phase 7 Task 5)
9f2826c cpp-common/lucene/index: extend LiveIndexWriterConfig with Phase 7 settings (Phase 7 Task 4)
f356e3c cpp-common/lucene/index: IndexFileDeleter (Phase 7 Task 3)
9f39229 cpp-common/lucene/index: MergePolicy + NoMergePolicy + MergeScheduler + SerialMergeScheduler (Phase 7 Tasks 1-2)
920eceb plan(cpp-luindex-phase-7): IndexWriter orchestration
```
