# cpp-luindex Phase 8 — Driver Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the `cpp-luindex` driver — a standalone executable that mirrors DaCapo's `Luindex.java`. Walks DaCapo's line-doc input files, indexes each document via the cpp Lucene stack (Phases 1-7), and produces a Lucene-format directory that stock Java `DirectoryReader.open()` can consume.

**Architecture:** Standalone `cpp-luindex/main.cpp` + `Luindex.cpp` that drives `IndexWriter` (Phase 7) end-to-end. Same line-doc parsing as c-luindex (already validated against DaCapo's format). The cpp implementation produces a real Lucene index, not the simplified in-memory inverted index that c-luindex builds — Phase 8 is full-fidelity.

**Tech Stack:** C++17, CMake 3.16+, Phase 1-7 static libs (`cpp_common_lucene_*`).

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.8
- c-luindex driver: `benchmarks/c-luindex/luindex.c` — already-validated CLI shape and line-doc parsing
- Phase 7 exit: `cpp-common/lucene/PHASE7_EXIT.md` — IndexWriter is in place
- DaCapo source (vendored): `cpp-lusearch/upstream/dacapo/.../Luindex.java`
- DaCapo input data: `dacapo-23.11-MR2-chopin/dat/luindex/*.txt` (line-doc format: `title \t date \t body`)

**Fidelity rules (carried from Phases 1-7):**
1. Java class → C++ class with virtual dispatch.
2. `int64_t` for `long`. `int32_t` for `int`. NEVER C++ `long`.
3. `lucene::IOException` etc. propagate.
4. Use nested namespace syntax. Ignore clangd LSP warnings.
5. Wrap narrowing literals with `static_cast<int32_t>(...)`.

**Phase 8 scope (per design spec §6.8):**
- `cpp-luindex/main.cpp` + `cpp-luindex/Luindex.cpp` — the executable.
- CLI matching DaCapo's Luindex: input files, output directory, optional iterations.
- Per-line parsing: `title \t date \t body` → `Document` with `path` (StringField) + `contents` (TextField) + `modified` (StoredField int64).
- `IndexWriterConfig` matching DaCapo: `StandardAnalyzer`, `OpenMode::CREATE`, single-threaded.
- One `commit()` at end (DaCapo's pattern — buffer everything, single commit).

**Phase 8 exit (per design spec):** `./cpp-luindex <output-dir>` produces a directory that stock Java `DirectoryReader.open()` opens without error AND that cpp-lusearch reads back correctly.

---

## File structure after this plan

**Created in `cpp-luindex/`:**
- `cpp-luindex/main.cpp` — argv parsing + driver invocation.
- `cpp-luindex/Luindex.{hpp,cpp}` — `runLuindex(input_files, output_dir, iterations)` routine.
- `cpp-luindex/LinedocParser.{hpp,cpp}` — parse a `title \t date \t body` line into a Document. Reused from c-luindex's parsing logic.
- `cpp-luindex/CMakeLists.txt` — links against all Phase 1-7 cpp_common_lucene libs.

**Created tests:**
- `cpp-luindex/test_linedoc_parser_main.cpp` — verify parser handles tabs/empty fields/etc.
- `cpp-luindex/test_cpp_luindex_smoke_main.cpp` — run cpp-luindex on a tiny corpus, verify directory has expected segment files + cpp-lusearch can open it.

**Created (manual one-shot, committed):**
- `cpp-luindex/test_fixtures/tiny_corpus.txt` — ~10 line-doc lines.

**Created Makefile target:**
- `make cpp-luindex` — builds the executable.
- `make test-cpp-luindex-phase8` — runs Phase 8 tests.

---

## Exit criterion (per design spec §6.8)

Phase 8 is done when all four hold:

1. **Phase 1-7 unit tests still pass** — 85 pre-existing tests green.
2. **`cpp-luindex` builds.** `make -j4 cpp_luindex` produces a working executable.
3. **`test_cpp_luindex_smoke` green.** Run cpp-luindex on a tiny corpus; assert:
   - Directory has `segments_N`, `_0.si`, `_0.fnm`, codec files.
   - `cpp-lusearch::DirectoryReader::open(out_dir)` succeeds and `numDocs > 0`.
   - Stored field `path` matches inputs.
4. **Stock Java DirectoryReader can read the cpp-built index** (manual verification, documented in PHASE8_EXIT.md). Run a small `OpenAndCount.java` against the cpp output; expect non-zero `numDocs` + per-field term counts.

---

## Task 1: Linedoc parser

**Files:**
- Create: `cpp-luindex/LinedocParser.{hpp,cpp}`
- Test: `cpp-luindex/test_linedoc_parser_main.cpp`

Mirror c-luindex's `parse_linedoc_line` (search `cpp-luindex` C source for the function — it's defined inline in luindex.c around line 174).

API:
```cpp
namespace cppluindex {
struct LinedocFields {
  std::string path;       // == title
  int64_t modified;       // parsed from date string (epoch seconds, or just a hash if parsing fails)
  std::string contents;   // body
};

// Parse one line. Returns nullopt for empty/malformed lines.
std::optional<LinedocFields> parseLinedoc(const std::string& line);
}
```

Format: `<title>\t<date>\t<body>\n`. The `date` field can be an opaque string — for Phase 8 we just hash or seq-number it as `modified` since the actual format isn't critical for indexing tests (DaCapo doesn't query by date).

- [ ] **Step 1: Read c-luindex's parse_linedoc_line.**
- [ ] **Step 2: Implement.** ~30 lines. `std::getline(stream, field, '\t')` 3 times.
- [ ] **Step 3: Test.** Verify path/contents extracted; empty/malformed lines return nullopt.
- [ ] **Step 4: CMake + commit.**

```bash
git commit -m "cpp-luindex: LinedocParser (Phase 8 Task 1)"
```

---

## Task 2: Luindex driver routine

**Files:**
- Create: `cpp-luindex/Luindex.{hpp,cpp}`

API:
```cpp
namespace cppluindex {
struct LuindexOptions {
  std::vector<std::string> inputFiles;
  std::string outputDir;
  int32_t iterations = 1;
};

// Returns: number of documents indexed.
int64_t runLuindex(const LuindexOptions& opts);
}
```

`runLuindex` body:
1. Construct `lucene::store::NIOFSDirectory(outputDir)`.
2. Construct `IndexWriterConfig` with `StandardAnalyzer`, `OpenMode::CREATE`.
3. Construct `IndexWriter`.
4. For each input file:
   - Open as a `std::ifstream`.
   - For each line: parse via `parseLinedoc`. Construct Document with:
     - `StringField("path", fields.path, true /* stored */)`
     - `TextField("contents", fields.contents, false /* not stored — DaCapo doesn't store body */)` — verify DaCapo's setup; if it does store body, set true.
     - `StoredField("modified", fields.modified)`
   - `writer.addDocument(doc); ++docCount;`
5. `writer.commit(); writer.close();`
6. Return docCount.

- [ ] **Step 1: Skim DaCapo's Luindex.java** (check `cpp-lusearch/upstream/dacapo/...` for vendored copy). Note exact field types and stored-flag.
- [ ] **Step 2: Implement Luindex.{hpp,cpp}.**
- [ ] **Step 3: CMake + commit.** No standalone test (smoke test in Task 4 covers it).

```bash
git commit -m "cpp-luindex: Luindex driver routine (Phase 8 Task 2)"
```

---

## Task 3: cpp-luindex executable + main.cpp

**Files:**
- Create: `cpp-luindex/main.cpp`
- Create: `cpp-luindex/CMakeLists.txt` (or extend existing top-level)

`main.cpp` argv parsing mirrors c-luindex/luindex.c:
```
Usage: cpp-luindex (-s <size> | --linedoc <file>...) [options]

Input (choose one):
  -s <size>          DaCapo preset: small | default | large
  --linedoc <files>  Manual input files

Options:
  -n <N>             Iterations (default: 1)
  --output <dir>     Output directory (default: ./index)
```

For Phase 8, `-s` resolves to a hardcoded list of files in `dacapo-23.11-MR2-chopin/dat/luindex/`. (size=small → first N files, etc. — match c-luindex's resolution.)

CMake:
```cmake
add_executable(cpp_luindex cpp-luindex/main.cpp cpp-luindex/Luindex.cpp cpp-luindex/LinedocParser.cpp)
target_link_libraries(cpp_luindex PRIVATE
    cpp_common_lucene_index_writer
    cpp_common_lucene_documents_writer
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_document
    cpp_common_lucene_standard_analyzer
    cpp_common_lucene_fs_directory
    # ... whatever else is needed
)
```

- [ ] **Step 1: Write main.cpp.**
- [ ] **Step 2: Write CMakeLists.txt.**
- [ ] **Step 3: Build:** `make -j4 cpp_luindex` succeeds.
- [ ] **Step 4: Sanity smoke run on a hand-crafted 3-line input file.**
- [ ] **Step 5: Commit.**

```bash
git commit -m "cpp-luindex: main.cpp + CMakeLists.txt (Phase 8 Task 3)"
```

---

## Task 4: Phase 8 EXIT GATE — smoke test

**Files:**
- Create: `cpp-luindex/test_cpp_luindex_smoke_main.cpp`
- Create: `cpp-luindex/test_fixtures/tiny_corpus.txt` — ~10 line-doc lines (commit; ASCII).

Test design:
1. Set up output dir.
2. Invoke `cppluindex::runLuindex({{tiny_corpus.txt}, outDir, 1})`.
3. Open via cpp-lusearch::DirectoryReader::open(outDir).
4. Assert: `numDocs() == 10` (or whatever the fixture has), `getField("path", doc=0)` matches input line 0's title.
5. Walk terms in `contents`, confirm at least one expected term ("the", "and") appears in multiple docs.

CMake:
```cmake
add_executable(cpp_luindex_test_smoke cpp-luindex/test_cpp_luindex_smoke_main.cpp cpp-luindex/Luindex.cpp cpp-luindex/LinedocParser.cpp)
target_link_libraries(cpp_luindex_test_smoke PRIVATE
    cpp_common_lucene_index_writer
    cpp_common_lucene_standard_analyzer
    # ... DirectoryReader deps from cpp-lusearch
)
add_test(NAME cpp_luindex_smoke COMMAND cpp_luindex_test_smoke)
set_tests_properties(cpp_luindex_smoke PROPERTIES LABELS "unit")
```

- [ ] **Step 1: Write tiny_corpus.txt.**
- [ ] **Step 2: Write the test.**
- [ ] **Step 3: CMake + build + run + commit.**

```bash
git commit -m "cpp-luindex: smoke test exit gate (Phase 8 Task 4)"
```

---

## Task 5: PHASE8_EXIT.md + Makefile umbrella

**Files:**
- Modify: top-level `Makefile` — add `test-cpp-luindex-phase8` target.
- Create: `cpp-luindex/PHASE8_EXIT.md` (or `cpp-common/lucene/PHASE8_EXIT.md`).

```makefile
.PHONY: test-cpp-luindex-phase8
test-cpp-luindex-phase8:
	@echo "Running cpp-luindex Phase 8 driver tests..."
	cd benchmarks/build && cmake .. && $(MAKE) -j4 \
	  cpp_luindex \
	  cpp_luindex_test_linedoc_parser \
	  cpp_luindex_test_smoke
	cd benchmarks/build && ctest --output-on-failure -R '^cpp_luindex_(linedoc_parser|smoke)$$'
	@echo "Phase 8 tests: PASS"
```

PHASE8_EXIT.md sections (mirror PHASE7_EXIT.md):
- Goal recap.
- Tasks 1-5 with artifact paths + commit SHAs.
- Tests passing.
- Phase 1-7 still green.
- Known follow-ups: stock Java DirectoryReader cross-validation as a manual one-shot (the cpp-built fixture should open cleanly).
- Phase 9 starting point: four-way equivalence gate.

```bash
git commit -m "cpp-luindex: Phase 8 exit summary + test-cpp-luindex-phase8 target (Phase 8 Task 5)"
```

---

## Phase 8 completion checklist

- [ ] All Phase 1-7 tests still green (85).
- [ ] `cpp_luindex` executable builds.
- [ ] `cpp_luindex_test_smoke` green — cpp-built index opens via cpp-lusearch.
- [ ] `cpp-luindex/PHASE8_EXIT.md` committed.
- [ ] (Optional) Stock Java DirectoryReader smoke test on a small cpp-built index — manual.

If all pass: Phase 8 done. Next: Phase 9 (four-way equivalence gate) per design spec §6.9.

---

## Notes for executors

- **DaCapo's Luindex.java** is the spec for what gets indexed. If `cpp-lusearch/upstream/dacapo/.../Luindex.java` doesn't exist (DaCapo source vendoring), reference c-luindex's `luindex.c` instead — it's been validated against DaCapo's behavior.
- **Field setup matters.** DaCapo uses `path` (StringField, stored), `contents` (TextField, indexed but not stored body), `modified` (StoredField long). Match this exactly.
- **One commit at end** — Phase 7 supports multi-commit, but DaCapo's pattern is one commit. Keep it simple.
- **No deletes, no merges** (Phase 7 simplifications already enforce this).
