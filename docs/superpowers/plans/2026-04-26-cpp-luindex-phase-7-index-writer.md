# cpp-luindex Phase 7 — IndexWriter Orchestration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Port Lucene 9.7.0's `IndexWriter` user-facing API + minimal merge/deletion scaffolding so cpp code can `addDocument` / `commit` / `close` to produce a valid Lucene index, with cpp-lusearch (Phase 3) reading it back correctly.

**Architecture:** Class-by-class transliteration mirroring Phases 2/4/5/6. Phase 5's `DocumentsWriter` already handles per-doc indexing + flush; Phase 7 wraps it with the user-facing IndexWriter surface, manages `segments_N` commit lifecycle, and adds minimal merge/deletion scaffolding for class-graph fidelity (DaCapo's luindex never deletes and uses `NoMergePolicy`). The Java `IndexWriter` is 6559 lines but ~90% is multi-threading, merges, and deletes — Phase 7 ports the addDocument/commit/close paths and stubs the rest.

**Tech Stack:** C++17, CMake 3.16+, Phase 1+2+3+4+5+6 static libs (`cpp_common_lucene_*`).

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.7
- Phase 5 exit: `cpp-common/lucene/PHASE5_EXIT.md` — DocumentsWriter is already in place
- Phase 6 exit: `cpp-common/lucene/PHASE6_EXIT.md` — StandardAnalyzer ready
- Vendored Lucene Java sources:
  - `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/IndexWriter.java` (6559 lines — heavily simplified port)
  - `.../index/IndexWriterConfig.java` (Phase 5 has minimal stub — extend)
  - `.../index/MergePolicy.java` (925 lines — abstract; Phase 7 ports interface only)
  - `.../index/NoMergePolicy.java` (121 lines — concrete)
  - `.../index/MergeScheduler.java` (110 lines — abstract)
  - `.../index/SerialMergeScheduler.java` (44 lines — concrete)
  - `.../index/IndexFileDeleter.java` (726 lines — heavily simplified)
  - `.../index/DirectoryReader.java` (428 lines — extend Phase 3 with `open(IndexWriter)`)

**Fidelity rules (carried from Phases 1-6):**
1. Java class → C++ class held via `shared_ptr`. Virtual dispatch on abstracts.
2. Each class in own `.hpp/.cpp` pair under namespace mirroring Java package.
3. Per-class STATIC library: `cpp_common_lucene_<snake>`.
4. `int64_t` for `long`. `int32_t` for `int`. NEVER C++ `long`.
5. Exceptions propagate (`std::runtime_error` / `lucene::IOException`).
6. Forward decl over full include in headers.
7. Use nested namespace syntax. Ignore clangd LSP warnings.
8. Wrap narrowing literals with `static_cast<int32_t>(...)` if `-Wnarrowing` fires.

**Phase 7 simplifications (per design spec §6.7 + plan):**
- **NoMergePolicy only.** TieredMergePolicy is referenced but stubbed to a no-op. No actual merge work; segments accumulate.
- **No deletes.** `IndexWriter::deleteDocuments`, `updateDocument`, `BufferedUpdates`, `DocumentsWriterDeleteQueue` — port the API surface but make it throw `UnsupportedOperationException` or no-op. DaCapo never deletes.
- **No SoftDeletes.**
- **Single-threaded.** All `synchronized` blocks become no-ops. Phase 5's DWPT pool already returns one ThreadState.
- **`commit()` is synchronous.** No 2-phase commit (`prepareCommit` is a no-op alias for the file write).
- **No `IndexCommit` history.** `IndexWriter` keeps only the current `segments_N`; old ones are deleted by the file deleter when superseded.
- **No reader pooling / NRT (`getReader()`).** `DirectoryReader::open(IndexWriter)` is implemented as: ensure committed segments + delegate to existing `DirectoryReader::open(Directory)`. Phase 3's path opens the disk-flushed segments.
- **Minimal `IndexFileDeleter`.** Just track refcounts on segment files; delete unreferenced ones on every commit.

---

## File structure after this plan

**Created in `cpp-common/lucene/index/`:**
- `MergePolicy.{hpp,cpp}` — abstract; minimal Java surface (OneMerge, MergeSpecification — both stub).
- `NoMergePolicy.{hpp,cpp}` — concrete: always returns `null` from `findMerges/findForcedMerges`.
- `MergeScheduler.{hpp,cpp}` — abstract.
- `SerialMergeScheduler.{hpp,cpp}` — concrete (no-op for Phase 7 since NoMergePolicy returns no merges).
- `IndexFileDeleter.{hpp,cpp}` — refcount-based file deletion on commit.
- `IndexWriter.{hpp,cpp}` — top-level user-facing API.

**Modified in `cpp-common/lucene/index/`:**
- `IndexWriterConfig.{hpp,cpp}` (Phase 5 stub) — extend with: `setMergePolicy`, `setMergeScheduler`, `setIndexDeletionPolicy` stub, `setSimilarity` stub.
- `LiveIndexWriterConfig.{hpp,cpp}` — same.

**Modified in `cpp-lusearch/`:**
- `DirectoryReader.{hpp,cpp}` (Phase 3) — add static `open(IndexWriter& writer)` overload. Body: ensure writer has committed; then delegate to existing `open(Directory)`.

**Created tests:**
- `test_no_merge_policy_main.cpp`
- `test_index_file_deleter_main.cpp`
- `test_index_writer_smoke_main.cpp` — write 3 docs, commit, close; assert directory has expected files.
- `test_index_writer_round_trip_main.cpp` — **PHASE 7 EXIT GATE.** Use `IndexWriter` API to write 5 docs across 2 commits (force per-commit flushes); reopen via `DirectoryReader::open()`; assert all docs/terms readable.

---

## Exit criterion (per design spec §6.7)

Phase 7 is done when all four hold:

1. **Phase 1+2+3+4+5+6 unit tests still pass** — 81 pre-existing tests green.
2. **All new Phase 7 unit tests pass** — every new test binary green via `make test-cpp-lucene-phase7` (new umbrella).
3. **`test_index_writer_round_trip` green (THE EXIT GATE)** — `IndexWriter::addDocument` x N; `commit()`; `close()`. Directory has `segments_N` + `.si`/`.fnm`/codec files. Reading back via cpp-lusearch (Phase 3 path) produces correct results.
4. **Multi-segment commit works** — second `commit()` after more docs produces `_1.*` segment files alongside `_0.*` and the new `segments_2` references both.

---

## Task 1: MergePolicy abstract + NoMergePolicy

**Files:**
- Create: `cpp-common/lucene/index/MergePolicy.{hpp,cpp}` (abstract, minimal surface)
- Create: `cpp-common/lucene/index/NoMergePolicy.{hpp,cpp}` (concrete)
- Test: `cpp-common/lucene/test_no_merge_policy_main.cpp`

**Reference Java:**
- `MergePolicy.java` (925 lines — port the abstract interface only; concrete merge logic is stubbed)
- `NoMergePolicy.java` (121 lines)

**Phase 7 minimal API:**
```cpp
namespace lucene::index {

class SegmentInfos;
class IndexWriter;

class MergePolicy {
 public:
  // Phase 7: stub inner classes — no actual merge work.
  struct OneMerge {};
  struct MergeSpecification {
    std::vector<std::shared_ptr<OneMerge>> merges;
  };
  enum class MergeTrigger { EXPLICIT, SEGMENT_FLUSH, FULL_FLUSH };

  virtual ~MergePolicy() = default;

  // Returns null (or empty MergeSpecification) for NoMergePolicy.
  virtual std::shared_ptr<MergeSpecification> findMerges(
      MergeTrigger trigger,
      std::shared_ptr<SegmentInfos> infos,
      IndexWriter& writer) = 0;

  // Stubs for Phase 7:
  virtual std::shared_ptr<MergeSpecification> findForcedMerges(
      std::shared_ptr<SegmentInfos>, int32_t /*maxNumSegments*/, IndexWriter&) {
    return nullptr;
  }
  virtual std::shared_ptr<MergeSpecification> findForcedDeletesMerges(
      std::shared_ptr<SegmentInfos>, IndexWriter&) {
    return nullptr;
  }
};

class NoMergePolicy : public MergePolicy {
 public:
  static std::shared_ptr<NoMergePolicy> INSTANCE();
  std::shared_ptr<MergeSpecification> findMerges(
      MergeTrigger, std::shared_ptr<SegmentInfos>, IndexWriter&) override {
    return nullptr;  // no merges, ever
  }
};

}
```

- [ ] **Step 1: Read both Java files (skim — most is unused for Phase 7).**
- [ ] **Step 2: Write `MergePolicy.{hpp,cpp}` with the minimal surface.**
- [ ] **Step 3: Write `NoMergePolicy.{hpp,cpp}`.**
- [ ] **Step 4: Test — verify `INSTANCE()` returns a singleton and `findMerges` returns null.**
- [ ] **Step 5: CMake.**
- [ ] **Step 6: Build + test + commit.**

```bash
git commit -m "cpp-common/lucene/index: MergePolicy + NoMergePolicy abstract (Phase 7 Task 1)"
```

---

## Task 2: MergeScheduler + SerialMergeScheduler

**Files:**
- Create: `cpp-common/lucene/index/MergeScheduler.{hpp,cpp}` (abstract)
- Create: `cpp-common/lucene/index/SerialMergeScheduler.{hpp,cpp}` (concrete; no-op for NoMergePolicy)

**Reference Java:** `MergeScheduler.java` (110), `SerialMergeScheduler.java` (44)

**Phase 7 API:**
```cpp
namespace lucene::index {
class MergeScheduler {
 public:
  virtual ~MergeScheduler() = default;
  // Phase 7: NoMergePolicy never invokes this. Stub.
  virtual void merge(IndexWriter& writer, MergePolicy::MergeTrigger trigger) {}
  virtual void close() {}
};

class SerialMergeScheduler : public MergeScheduler {
 public:
  void merge(IndexWriter& writer, MergePolicy::MergeTrigger) override;
  void close() override {}
};
}
```

`SerialMergeScheduler::merge` body (per Java but simplified): pull pending merges from the writer; for each, run synchronously. With NoMergePolicy, the merge queue is always empty — body is effectively a no-op.

- [ ] **Steps 1-6 standard pattern.** No standalone test.

```bash
git commit -m "cpp-common/lucene/index: MergeScheduler + SerialMergeScheduler (Phase 7 Task 2)"
```

---

## Task 3: IndexFileDeleter

**Files:**
- Create: `cpp-common/lucene/index/IndexFileDeleter.{hpp,cpp}` (~726 Java lines — port the refcount + commit-cleanup paths; ~150 cpp lines)
- Test: `cpp-common/lucene/test_index_file_deleter_main.cpp`

**Reference Java:** `IndexFileDeleter.java` (726 lines)

**Phase 7 minimal API:**
```cpp
namespace lucene::index {

class IndexFileDeleter {
 public:
  IndexFileDeleter(std::shared_ptr<lucene::store::Directory> dir,
                   std::shared_ptr<SegmentInfos> currentSegments);

  // Increment refcounts for files in the given SegmentInfos.
  void incRef(std::shared_ptr<SegmentInfos> sis);
  void incRef(const std::vector<std::string>& files);

  // Decrement; delete files whose refcount drops to zero AND aren't
  // listed in the current segments_N.
  void decRef(std::shared_ptr<SegmentInfos> sis);
  void decRef(const std::vector<std::string>& files);

  // After a successful commit: delete all files not referenced by `currentSegments`.
  void checkpoint(std::shared_ptr<SegmentInfos> currentSegments);

  // Force delete on close.
  void close();

  // For tests: how many files have non-zero refcount.
  size_t getNumReferenced() const { return refCounts_.size(); }

 private:
  std::shared_ptr<lucene::store::Directory> directory_;
  std::unordered_map<std::string, int32_t> refCounts_;
  std::shared_ptr<SegmentInfos> currentSegments_;
};

}
```

`checkpoint(newSegments)`:
1. `incRef(newSegments);`
2. `decRef(currentSegments_);`
3. `currentSegments_ = newSegments;`
4. Iterate `directory_->listAll()`; for any file not in `refCounts_` AND matching codec naming pattern (segment-prefixed: `_N.*` or `segments_*`), delete it.

`incRef`/`decRef` per file: bump the refcount; on decRef-to-zero, mark the file pending-delete (or delete immediately).

- [ ] **Steps 1-6 standard pattern.** Test:
  - Construct with empty SegmentInfos (no files yet).
  - `incRef(["_0.si", "_0.fnm", "_0.tim"])` — refcounts go to 1.
  - `decRef(["_0.si"])` — refcount drops to 0; `_0.si` queued for deletion (or deleted).
  - `checkpoint({"_0.fnm", "_0.tim"})` — `_0.si` should be gone (it wasn't in the new segments).

```bash
git commit -m "cpp-common/lucene/index: IndexFileDeleter (Phase 7 Task 3)"
```

---

## Task 4: Extend LiveIndexWriterConfig + IndexWriterConfig

**Files:**
- Modify: `cpp-common/lucene/index/LiveIndexWriterConfig.{hpp,cpp}` (Phase 5 stub)
- Modify: `cpp-common/lucene/index/IndexWriterConfig.{hpp,cpp}` (Phase 5 stub)

Add settings needed by Phase 7:
- `MergePolicy` (default `NoMergePolicy::INSTANCE()`)
- `MergeScheduler` (default `SerialMergeScheduler`)
- `useCompoundFile` (default false)
- `commitOnClose` (default true)

```cpp
class LiveIndexWriterConfig {
 public:
  // Existing Phase 5 settings...
  std::shared_ptr<MergePolicy> getMergePolicy() const { return mergePolicy_; }
  std::shared_ptr<MergeScheduler> getMergeScheduler() const { return mergeScheduler_; }
  bool getUseCompoundFile() const { return useCompoundFile_; }
  bool getCommitOnClose() const { return commitOnClose_; }
  // ... setters mirror Java
 protected:
  std::shared_ptr<MergePolicy> mergePolicy_ = NoMergePolicy::INSTANCE();
  std::shared_ptr<MergeScheduler> mergeScheduler_ = std::make_shared<SerialMergeScheduler>();
  bool useCompoundFile_ = false;
  bool commitOnClose_ = true;
};
```

- [ ] **Steps 1-6 standard pattern.** No new test; existing `LiveIndexWriterConfig` test (if any) still passes.

```bash
git commit -m "cpp-common/lucene/index: extend LiveIndexWriterConfig with Phase 7 settings (Phase 7 Task 4)"
```

---

## Task 5: IndexWriter — addDocument + commit + close

**Files:**
- Create: `cpp-common/lucene/index/IndexWriter.{hpp,cpp}` (~6559 Java lines — port ~300 cpp lines covering addDocument/commit/close)
- Test: `cpp-common/lucene/test_index_writer_smoke_main.cpp`

**Reference Java:** `IndexWriter.java` (6559 lines — port a tiny slice)

**Phase 7 minimal API:**
```cpp
namespace lucene::index {

class IndexWriter {
 public:
  IndexWriter(std::shared_ptr<lucene::store::Directory> directory,
              std::shared_ptr<IndexWriterConfig> config);
  ~IndexWriter();

  void addDocument(const lucene::document::Document& doc);

  // Phase 7 stubs (DaCapo never invokes):
  void deleteDocuments(/*Term[]*/);  // throws UnsupportedOperationException
  void updateDocument(/*Term, Document*/);  // throws

  // Returns the (eventual) commit's "sequence number" — Phase 7 simplification: just an int64 counter.
  int64_t commit();

  // Close. If commitOnClose, calls commit() first.
  void close();

  // For tests:
  int64_t maxDoc() const { return numDocsBuffered_ + numDocsCommitted_; }
  int32_t getNumActiveDWPTs() const { return docsWriter_->numActiveDWPT(); }
  std::shared_ptr<SegmentInfos> getCurrentSegmentInfos() const { return segmentInfos_; }

 private:
  std::shared_ptr<lucene::store::Directory> directory_;
  std::shared_ptr<IndexWriterConfig> config_;
  std::shared_ptr<DocumentsWriter> docsWriter_;
  std::shared_ptr<SegmentInfos> segmentInfos_;
  std::shared_ptr<IndexFileDeleter> deleter_;
  int64_t numDocsBuffered_ = 0;
  int64_t numDocsCommitted_ = 0;
  int32_t segmentCounter_ = 0;
  bool closed_ = false;
};

}
```

`addDocument(doc)`:
1. Delegate to `docsWriter_->updateDocument(doc)`.
2. If a `FlushedSegment` was returned, append it to `segmentInfos_` (as a `SegmentCommitInfo`).
3. `numDocsBuffered_++`.

`commit()`:
1. `auto segments = docsWriter_->flushAllThreads();`
2. For each FlushedSegment, append to `segmentInfos_`.
3. Bump generation: `segmentInfos_->setLastGeneration(...)`, `segmentInfos_->setGeneration(...)`.
4. Write `segments_N` via `segmentInfos_->write(directory_)` then `directory_->rename("pending_segments_N", "segments_N")`.
5. `deleter_->checkpoint(segmentInfos_);` — deletes orphaned files.
6. `numDocsCommitted_ += numDocsBuffered_; numDocsBuffered_ = 0;`
7. Return generation as int64.

`close()`:
1. If `closed_`, return.
2. If `commitOnClose && numDocsBuffered_ > 0`, call `commit()`.
3. `docsWriter_->close(); deleter_->close();`
4. `closed_ = true;`

**Smoke test (`test_index_writer_smoke_main.cpp`):**
- Create temp dir, IndexWriter.
- `addDocument` 3 times.
- `commit();`
- `close();`
- Assert directory contains: `segments_1`, `_0.si`, `_0.fnm`, `_0_Lucene90_0.tim` etc.
- No assertion on actual content — that's Task 6.

- [ ] **Steps 1-6 standard pattern. Budget: 1 full session.**

```bash
git commit -m "cpp-common/lucene/index: IndexWriter (Phase 7 Task 5)"
```

---

## Task 6: DirectoryReader::open(IndexWriter) + Phase 7 round-trip exit gate

**Files:**
- Modify: `cpp-lusearch/DirectoryReader.{hpp,cpp}` — add `static open(IndexWriter& writer)` overload.
- Create: `cpp-common/lucene/test_index_writer_round_trip_main.cpp` — **EXIT GATE**.

**Reference Java:** `DirectoryReader.java` lines for `open(IndexWriter)` (~50 lines).

**API:**
```cpp
namespace cpplusearch {
class DirectoryReader {
 public:
  // Existing static open(string dir).
  static std::shared_ptr<DirectoryReader> open(const std::string& dir);
  // NEW: open after committing the writer.
  static std::shared_ptr<DirectoryReader> open(lucene::index::IndexWriter& writer);
};
}
```

`open(IndexWriter&)` body:
1. Force a commit via `writer.commit()`.
2. Get the directory path from the writer (add a getter).
3. Delegate to `open(string)`.

**Exit gate test (`test_index_writer_round_trip_main.cpp`):**
1. Create temp dir + IndexWriter with `WhitespaceAnalyzer` (or StandardAnalyzer — pick one and stick).
2. `addDocument` 3 docs (path/contents/modified — same as Phase 5 exit gate).
3. `commit();`
4. `addDocument` 2 more docs.
5. `commit();`
6. `close();`
7. Open via `DirectoryReader::open(dir)`.
8. Assert `numDocs() == 5`, walk all stored fields, assert all terms readable in `contents`.
9. Verify directory has `_0.*` AND `_1.*` segment files (multi-segment commit).
10. Verify only the latest `segments_N` exists (older deleted by IndexFileDeleter).

- [ ] **Steps 1-6.** This is the Phase 7 exit gate.

```bash
git commit -m "cpp-common/lucene + cpp-lusearch: IndexWriter round-trip + DirectoryReader::open(IndexWriter) (Phase 7 Task 6)"
```

---

## Task 7: PHASE7_EXIT.md + Makefile umbrella

**Files:**
- Modify: top-level `Makefile` — add `test-cpp-lucene-phase7` target.
- Create: `cpp-common/lucene/PHASE7_EXIT.md`.

```makefile
.PHONY: test-cpp-lucene-phase7
test-cpp-lucene-phase7:
	@echo "Running cpp-common/lucene Phase 7 IndexWriter tests..."
	cd benchmarks/build && cmake .. && $(MAKE) -j4 \
	  cpp_common_lucene_test_no_merge_policy \
	  cpp_common_lucene_test_index_file_deleter \
	  cpp_common_lucene_test_index_writer_smoke \
	  cpp_common_lucene_test_index_writer_round_trip
	cd benchmarks/build && ctest --output-on-failure -R '^cpp_common_lucene_(no_merge_policy|index_file_deleter|index_writer_smoke|index_writer_round_trip)$$'
	@echo "Phase 7 tests: PASS"
```

PHASE7_EXIT.md mirror of PHASE6_EXIT.md.

```bash
git commit -m "cpp-common/lucene: Phase 7 exit summary + test-cpp-lucene-phase7 target (Phase 7 Task 7)"
```

---

## Phase 7 completion checklist

- [ ] All Phase 1+2+3+4+5+6 tests still green (81).
- [ ] All Phase 7 unit tests pass (~4 new).
- [ ] `cpp_common_lucene_test_index_writer_round_trip` green — multi-segment write + readback works.
- [ ] `cpp-common/lucene/PHASE7_EXIT.md` committed.

If all pass: Phase 7 done. Next: Phase 8 (cpp-luindex driver) per design spec §6.8.

---

## Notes for executors

- **`IndexWriter` is huge in Java** (6559 lines). Port only the addDocument/commit/close paths; stub everything else with `throw std::runtime_error("X not in Phase 7")`.
- **`commit()` does the actual work** of producing segment files. `addDocument()` just buffers. This is fine for DaCapo's luindex pattern (one commit at the end).
- **The Phase 5 exit gate test (`test_documents_writer_flush`)** already does cpp DocumentsWriter → cpp readers. Phase 7 wraps DocumentsWriter with IndexWriter — most of the work is segments_N + IndexFileDeleter management.
- **DocumentsWriter::flushAllThreads** returns FlushedSegments (Phase 5). IndexWriter::commit consumes them and writes the manifest.
- **Multi-segment**: each commit creates a new segment (with NoMergePolicy). Two `commit()` calls → two segments → segments_2 references both.
