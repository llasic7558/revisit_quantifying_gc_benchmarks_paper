# cpp-luindex Phase 9 — Four-Way Round-Trip Equivalence Gate

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Final phase of the cpp-luindex/cpp-lusearch port. Build the four-way round-trip equivalence gate (`Java/Java ≡ Java/cpp ≡ cpp/Java ≡ cpp/cpp`) on the canonical DaCapo lusearch corpus, fix the two latent bugs that Phase 8 worked around (`TextField stored=false` field lookup + `StandardAnalyzer`-driven indexing), and exit the project.

**Architecture:** A Python harness (`test_cpp_luindex_equivalence.py`) drives all four cells:
- Build `java_index/` via `dacapo-luindex.jar` (DaCapo's own indexer) on the canonical corpus.
- Build `cpp_index/` via the cpp-luindex driver on the same corpus, with the workarounds reverted.
- Run cpp-lusearch's query set against both directories twice — once with cpp-lusearch (Phase 3 read-side) and once with stock Java `IndexSearcher` (a tiny new `DumpTopDocs.java` reference tool).
- Match results by canonical doc identifier `path` (not docID, which differs between writers).
- Per-query top-K overlap and BM25 score deltas must clear retuned tolerances.

**Tech Stack:** C++17, CMake 3.16+, Python 3.13+, pytest, JDK 11+, DaCapo 23.11 chopin, Phase 1–8 cpp-* libs.

**Reference files:**
- Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.9 + §7.3
- Phase 8 exit + workaround docs: `cpp-luindex/PHASE8_EXIT.md`
- DaCapo input corpus: `dacapo-23.11-MR2-chopin/dat/luindex/*.{txt,md}` (line-doc format)
- DaCapo indexer jar: `dacapo-23.11-MR2-chopin/jar/luindex/dacapo-luindex.jar`
- Existing four-way harness reference: `cpp-lusearch/test_lusearch_equivalence.py`
- BM25 tolerance baseline: commit `89862ca` (`HIT_MISS_AGREEMENT_MIN`, `TOP10_OVERLAP_MIN`, `KENDALL_TAU_MIN`, `SCORE_RELATIVE_ERROR_MAX`)
- Phase 8 workaround source: `cpp-luindex/Luindex.cpp:32–80`
- Phase 8 smoke test: `cpp-luindex/test_cpp_luindex_smoke_main.cpp`

**Fidelity rules (carried from Phases 1–8):**
1. Java class → C++ class with virtual dispatch.
2. `int64_t` for `long`, `int32_t` for `int`. Never C++ `long`.
3. `lucene::IOException` etc. propagate.
4. Use nested namespace syntax. Ignore clangd LSP warnings.
5. Wrap narrowing literals with `static_cast<int32_t>(...)`.

**Phase 9 scope (per design spec §6.9):**
- Java reference indexer wrapper (`DaCapoIndexBuilder.java`): runs `dacapo-luindex.jar` on the canonical corpus and dumps to a directory.
- Java reference searcher (`DumpTopDocs.java`): opens any Lucene 9.7.0 index, runs the cpp-lusearch query set, emits TSV (`term \t rank \t path \t score`).
- Two latent-bug fixes — `stored=false` TextField lookup + `StandardAnalyzer` end-to-end.
- Phase 8 `Luindex.cpp` workarounds reverted to `stored=false` + `StandardAnalyzer`.
- Four-way diff harness `test_cpp_luindex_equivalence.py` with retuned tolerances.
- Makefile umbrella target `test-cpp-luindex-phase9`.
- `PHASE9_EXIT.md`.

**Phase 9 exit (per design spec):**
- All four cells (Java/Java, Java/cpp, cpp/Java, cpp/cpp) run.
- All four pairwise diffs pass the §7.3 comparison rules at the retuned tolerances.
- Existing 87 ctest cases still green.

---

## File structure after this plan

**Created in `cpp-luindex/`:**
- `cpp-luindex/java_reference/DaCapoIndexBuilder.java` — invokes `dacapo-luindex.jar`'s indexing path on a given corpus, writing to a target directory.
- `cpp-luindex/java_reference/DumpTopDocs.java` — opens a Lucene 9.7.0 index via stock `DirectoryReader`, runs cpp-lusearch's query set, emits a TSV.
- `cpp-luindex/java_reference/build.sh` — javac wrapper that pins the Lucene 9.7.0 classpath.
- `cpp-luindex/test_cpp_luindex_equivalence.py` — the four-way diff harness.
- `cpp-luindex/test_fixtures/queries_phase9.txt` — copy of the cpp-lusearch query subset used by the harness.

**Modified:**
- `cpp-luindex/Luindex.cpp` — revert `stored=true` workaround on `contents` field and switch back to `StandardAnalyzer`.
- One or more cpp-common files needed to fix the two latent bugs (Tasks 3 + 4 record exact paths once the bugs are localized).
- `cpp-luindex/CMakeLists.txt` — register `cpp_luindex_equivalence` pytest target via CTest's `add_test`.

**Created at top level:**
- `cpp-luindex/PHASE9_EXIT.md` — exit summary.

**Modified Makefile target:**
- `make test-cpp-luindex-phase9` — runs Phase 9 tests including the four-way gate.

---

## Exit criterion (per design spec §6.9)

Phase 9 is done when all six hold:

1. Phase 1–8 unit tests still pass — 87 pre-existing ctest cases green.
2. `cpp-luindex/Luindex.cpp` indexes `contents` with `stored=false` AND `StandardAnalyzer` (workarounds reverted).
3. cpp-luindex's smoke test (`cpp_luindex_smoke`) still passes after revert.
4. `dacapo-luindex.jar` produces `java_index/` over the canonical corpus.
5. `cpp-luindex` produces `cpp_index/` over the same canonical corpus, readable by both stock Java `DirectoryReader` and cpp-lusearch.
6. `pytest cpp-luindex/test_cpp_luindex_equivalence.py` passes all four pairwise diff tests at retuned tolerances.

---

## Task 1: Phase 9 scaffold + DaCapo corpus discovery

**Files:**
- Create: `cpp-luindex/java_reference/` (directory)
- Create: `cpp-luindex/java_reference/.gitignore` (exclude `*.class`, `lib/`)
- Create: `cpp-luindex/test_fixtures/queries_phase9.txt`

This task lays out the Phase 9 directory and confirms the canonical corpus + Lucene 9.7.0 jars are in place before any code is written.

- [ ] **Step 1: Create java_reference directory and .gitignore**

```bash
mkdir -p cpp-luindex/java_reference
cat > cpp-luindex/java_reference/.gitignore <<'EOF'
*.class
lib/
out/
EOF
```

- [ ] **Step 2: Confirm DaCapo corpus is reachable**

Run: `ls -la dacapo-23.11-MR2-chopin/dat/luindex/`
Expected output includes (at minimum):
```
enwiki-1.txt
enwiki-2.txt
enwiki-abydos-copleston.md
enwiki-anarchism-abydos.md
```

If missing, run `./install_deps.sh --dacapo` and re-verify.

- [ ] **Step 3: Confirm DaCapo luindex jar is present**

Run: `ls -la dacapo-23.11-MR2-chopin/jar/luindex/dacapo-luindex.jar`
Expected: file exists and is non-empty.

- [ ] **Step 4: Confirm Lucene 9.7.0 jars are staged**

Run: `ls c-lusearch/lib/*.jar 2>&1 | head -20`
Expected output includes `lucene-core-9.7.0.jar`, `lucene-analysis-common-9.7.0.jar`, `lucene-queryparser-9.7.0.jar`. (cpp-lusearch reuses c-lusearch's jar staging — this convention is documented in `cpp-lusearch/test_lusearch_equivalence.py:43`.)

If missing, run `make -C c-lusearch lib/lucene-core-9.7.0.jar` (or the project's equivalent jar-staging target).

- [ ] **Step 5: Generate the Phase 9 query fixture**

Phase 9 reuses the same query set the existing `cpp-lusearch/test_lusearch_equivalence.py` harness uses (10-query small set, see `c-lusearch/data/queries/`).

Copy a snapshot of the query set to a Phase 9 fixture so this gate is reproducible without touching the c-lusearch staging:

```bash
mkdir -p cpp-luindex/test_fixtures
# Pick the same 10 query files c-lusearch uses for size=small.
ls c-lusearch/data/queries/ | head -10 > /tmp/phase9_query_filenames.txt
cat $(awk '{print "c-lusearch/data/queries/" $0}' /tmp/phase9_query_filenames.txt) \
    > cpp-luindex/test_fixtures/queries_phase9.txt
```

Verify: `wc -l cpp-luindex/test_fixtures/queries_phase9.txt`
Expected: at least 10 non-empty lines (one query term per line; Phase 9 uses single-term queries per design spec §7.3).

- [ ] **Step 6: Commit**

```bash
git add cpp-luindex/java_reference/.gitignore cpp-luindex/test_fixtures/queries_phase9.txt
git commit -m "$(cat <<'EOF'
cpp-luindex: Phase 9 scaffold (Phase 9 Task 1)

Create java_reference/ directory and seed Phase 9 query fixture
(10 single-term queries from c-lusearch's small set).

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 2: Java reference indexer (`DaCapoIndexBuilder.java`)

**Files:**
- Create: `cpp-luindex/java_reference/DaCapoIndexBuilder.java`
- Create: `cpp-luindex/java_reference/build.sh`

`dacapo-luindex.jar` is the standard DaCapo Harness — invoking it directly drops a side-effect-only output. We need a thin wrapper that drives the *same indexing API* DaCapo Luindex uses (`StandardAnalyzer`, `OpenMode.CREATE`, `IndexWriter.addDocument` per line-doc) and writes to a directory we choose.

The reference is identical in shape to `cpp-luindex/Luindex.cpp` so any divergence is purely in implementation language, not behavior.

- [ ] **Step 1: Write `DaCapoIndexBuilder.java`**

```java
// cpp-luindex/java_reference/DaCapoIndexBuilder.java
//
// Phase 9 reference indexer. Mirrors cpp-luindex/Luindex.cpp (after
// Phase 9 Task 5 revert) so the two indexers index the same data the
// same way and any divergence is purely the cpp port.
//
// Usage:
//   javac -cp <lucene-core>:<lucene-analysis-common> DaCapoIndexBuilder.java
//   java  -cp .:<lucene jars> DaCapoIndexBuilder <output-dir> <input-file> [more inputs ...]

import java.io.BufferedReader;
import java.io.FileReader;
import java.nio.file.Path;
import java.nio.file.Paths;

import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.Document;
import org.apache.lucene.document.Field;
import org.apache.lucene.document.StoredField;
import org.apache.lucene.document.StringField;
import org.apache.lucene.document.TextField;
import org.apache.lucene.index.IndexWriter;
import org.apache.lucene.index.IndexWriterConfig;
import org.apache.lucene.index.IndexWriterConfig.OpenMode;
import org.apache.lucene.store.FSDirectory;

public class DaCapoIndexBuilder {

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: DaCapoIndexBuilder <output-dir> <input-file> [more inputs ...]");
            System.exit(2);
        }

        Path outputDir = Paths.get(args[0]);
        long docCount = 0;
        long lineNum  = 0;

        try (FSDirectory dir = FSDirectory.open(outputDir);
             StandardAnalyzer analyzer = new StandardAnalyzer()) {

            IndexWriterConfig cfg = new IndexWriterConfig(analyzer);
            cfg.setOpenMode(OpenMode.CREATE);

            try (IndexWriter writer = new IndexWriter(dir, cfg)) {
                for (int i = 1; i < args.length; ++i) {
                    try (BufferedReader br = new BufferedReader(new FileReader(args[i]))) {
                        String line;
                        while ((line = br.readLine()) != null) {
                            ++lineNum;
                            // Parse line: title\tdate\tbody  (DaCapo line-doc format).
                            String[] parts = line.split("\t", -1);
                            if (parts.length < 3) {
                                continue;
                            }
                            String title    = parts[0];   // becomes "path"
                            String date     = parts[1];   // becomes "modified"
                            String body     = parts[2];   // becomes "contents"

                            Document doc = new Document();
                            doc.add(new StringField("path",     title, Field.Store.YES));
                            doc.add(new TextField  ("contents", body,  Field.Store.NO));
                            doc.add(new StoredField("modified", date));
                            writer.addDocument(doc);
                            ++docCount;
                        }
                    }
                }
                writer.commit();
            }
        }

        System.out.println("DaCapoIndexBuilder: indexed " + docCount + " documents from " +
                           (args.length - 1) + " file(s) into " + outputDir);
    }
}
```

- [ ] **Step 2: Write `build.sh`**

```bash
#!/usr/bin/env bash
# cpp-luindex/java_reference/build.sh
# Compile the Phase 9 Java reference tools against pinned Lucene 9.7.0.
set -euo pipefail
cd "$(dirname "$0")"

REPO_ROOT="$(cd ../.. && pwd)"
LUCENE_LIB="${REPO_ROOT}/c-lusearch/lib"

if [ ! -d "${LUCENE_LIB}" ]; then
    echo "ERROR: Lucene 9.7.0 jars not found at ${LUCENE_LIB}" >&2
    echo "Run: make -C c-lusearch lib/lucene-core-9.7.0.jar" >&2
    exit 1
fi

CP=$(printf '%s:' "${LUCENE_LIB}"/*.jar)
mkdir -p out
javac -d out -cp "${CP}" DaCapoIndexBuilder.java DumpTopDocs.java
echo "Built DaCapoIndexBuilder + DumpTopDocs into $(pwd)/out"
```

- [ ] **Step 3: Make build.sh executable**

```bash
chmod +x cpp-luindex/java_reference/build.sh
```

- [ ] **Step 4: Smoke-build the indexer (DumpTopDocs lands in Task 6 — write a stub now to satisfy build.sh)**

Create `cpp-luindex/java_reference/DumpTopDocs.java` with a minimal stub:

```java
// Phase 9 stub — full implementation in Task 6.
public class DumpTopDocs {
    public static void main(String[] args) {
        System.err.println("DumpTopDocs stub — implemented in Phase 9 Task 6.");
        System.exit(1);
    }
}
```

Then run:
```bash
cd cpp-luindex/java_reference && ./build.sh && cd ../..
```
Expected: `Built DaCapoIndexBuilder + DumpTopDocs into <repo>/cpp-luindex/java_reference/out`. Exit code 0. No `javac` errors.

- [ ] **Step 5: Run the indexer against one DaCapo file**

```bash
mkdir -p /tmp/phase9_java_index_smoke
java -cp "cpp-luindex/java_reference/out:$(printf '%s:' c-lusearch/lib/*.jar)" \
     DaCapoIndexBuilder /tmp/phase9_java_index_smoke \
     dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md
```

Expected stdout: `DaCapoIndexBuilder: indexed N documents from 1 file(s) into /tmp/phase9_java_index_smoke` with `N >= 1`.

Verify the index is well-formed:
```bash
ls /tmp/phase9_java_index_smoke
# Expected files: segments_1, write.lock, _0.cfe, _0.cfs, _0.si  (compound-file mode)
#   OR _0.fnm, _0.si, _0.fdt, _0.fdx, _0.fdm, _0.tim, _0.tip, _0.tmd, _0.doc, _0.pos, _0.nvd, _0.nvm, segments_1
```

- [ ] **Step 6: Commit**

```bash
git add cpp-luindex/java_reference/DaCapoIndexBuilder.java \
        cpp-luindex/java_reference/DumpTopDocs.java \
        cpp-luindex/java_reference/build.sh
git commit -m "$(cat <<'EOF'
cpp-luindex: Java reference indexer (Phase 9 Task 2)

DaCapoIndexBuilder.java mirrors cpp-luindex/Luindex.cpp's IndexWriter
config (StandardAnalyzer, OpenMode.CREATE, contents=TextField stored=false)
so the two indexers can be diffed apples-to-apples in Phase 9.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 3: Diagnose & fix latent bug #1 — TextField stored=false field lookup

**Bug summary (per `cpp-luindex/PHASE8_EXIT.md`):**
With `contents` declared as `TextField` with `stored=false`, after `IndexWriter::commit()` + `IndexWriter::close()`, the resulting cpp-built directory's `seg->terms("contents")` returns nullptr — even though `.fnm` lists `contents` and `.tim/.tip/.tmd` contain term data. With `stored=true` the same code works.

**Files (probe):**
- Create: `cpp-luindex/test_phase9_stored_false_probe_main.cpp`

**Files (fix — exact path determined by Step 4 below):**
- Most-likely-modified files (in order of suspicion):
  - `cpp-common/lucene/index/DefaultIndexingChain.cpp` (per-field allocation; the indexing path that decides whether to wire a field through `DocInverter`/`TermsHash` based on `IndexableFieldType`).
  - `cpp-common/lucene/index/IndexingChain.cpp` (the wrapping orchestrator).
  - `cpp-common/lucene/document/TextField.cpp` / `FieldType.cpp` — if the `stored=false` constructor sets the wrong `IndexableFieldType` flags.
  - `cpp-common/lucene/codecs/lucene90/Lucene90PostingsWriter.cpp` or `Lucene90BlockTreeTermsWriter.cpp` — if the writer drops a field whose stored bit is off.
  - `cpp-common/lucene/codecs/lucene90/Lucene94FieldInfosFormat.cpp` — if the .fnm `IndexOptions` byte is omitted under stored=false.

- [ ] **Step 1: Write a minimal probe binary (red)**

`cpp-luindex/test_phase9_stored_false_probe_main.cpp`:

```cpp
// Phase 9 Task 3 — Probe for latent bug #1.
//
// Reproduce the PHASE8_EXIT.md bug: with TextField stored=false on a
// trivial 3-doc corpus, cpp-lusearch's terms() call returns nullptr.
//
// This probe is what we'll iterate on to localize the divergence,
// then it stays as a regression test once the bug is fixed.
#include "Luindex.hpp"
#include "DirectoryReader.hpp"
#include "LuceneTerms.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;

int main() {
    // Tiny 3-line fixture.
    auto tmp = fs::temp_directory_path() / "phase9_t3_probe";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    auto fixture = tmp / "fixture.txt";
    {
        std::ofstream f(fixture);
        f << "doc/a\t2026-04-27\thello world\n";
        f << "doc/b\t2026-04-27\tlucene quick fox\n";
        f << "doc/c\t2026-04-27\tquick brown fox jumps\n";
    }

    cppluindex::LuindexOptions opts;
    opts.inputFiles = { fixture.string() };
    opts.outputDir  = (tmp / "index").string();
    opts.iterations = 1;
    int64_t n = cppluindex::runLuindex(opts);
    if (n != 3) { std::fprintf(stderr, "indexed %lld docs (expected 3)\n", (long long)n); return 1; }

    auto reader = cpplusearch::DirectoryReader::open(opts.outputDir);
    if (!reader)                       { std::fprintf(stderr, "FAIL: reader is null\n"); return 1; }
    if (reader->numDocs() != 3)        { std::fprintf(stderr, "FAIL: numDocs=%d (want 3)\n", reader->numDocs()); return 1; }
    if (reader->leaves().empty())      { std::fprintf(stderr, "FAIL: no leaves\n"); return 1; }

    auto seg   = reader->leaves()[0];
    auto terms = seg->terms("contents");
    if (!terms) {
        std::fprintf(stderr, "FAIL: terms(\"contents\") returned nullptr — bug #1 reproduced\n");
        return 1;
    }
    std::printf("PASS: terms(\"contents\") returned non-null — bug #1 fixed\n");
    return 0;
}
```

Wire it in `cpp-luindex/CMakeLists.txt` next to the existing smoke test target.

- [ ] **Step 2: Build the probe and confirm it fails (red)**

```bash
cd build && cmake .. > /dev/null && make -j4 cpp_luindex_test_phase9_stored_false_probe && cd ..
./build/cpp-luindex/cpp_luindex_test_phase9_stored_false_probe
```
Expected (BEFORE fix): exit code 1, stderr `FAIL: terms("contents") returned nullptr — bug #1 reproduced`.

If the probe unexpectedly passes, `Luindex.cpp` is still using `stored=true` (Phase 8 workaround). Edit `cpp-luindex/Luindex.cpp:78–79` to set `/*stored=*/false` on the `contents` TextField, rebuild, and rerun the probe — it must reproduce.

- [ ] **Step 3: Localize — instrument the write path**

Add temporary `std::fprintf(stderr, ...)` lines (or use `LUCENE_ASSERT`) at each of the candidate sites listed under "Files (fix)" above. Walk a single `addDocument` for the 3-doc fixture with these key questions printed at each step:

1. Does `DefaultIndexingChain::processDocument` see field `contents`? Print field name + `IndexOptions` + `Field.Store` value.
2. Does `processField` call `invertField` for `contents`? Print `indexed` flag (the per-field indexed-or-not decision).
3. Does `TermsHashPerField::add` get any tokens for `contents`?
4. After flush, does `Lucene94FieldInfosFormat::write` write field `contents` with non-`NONE` `IndexOptions`?
5. Does `Lucene90BlockTreeTermsWriter::write` enter `TermsWriter::write` for `contents`?

Record findings as a stderr dump committed alongside the diff in Step 5.

- [ ] **Step 4: Cross-check against Java**

Run the same 3-doc fixture through Java's `DaCapoIndexBuilder` (Task 2) and dump per-file content with the Lucene CLI:

```bash
mkdir -p /tmp/phase9_t3_java
java -cp "cpp-luindex/java_reference/out:$(printf '%s:' c-lusearch/lib/*.jar)" \
     DaCapoIndexBuilder /tmp/phase9_t3_java /tmp/phase9_t3_probe/fixture.txt
java -cp "$(printf '%s:' c-lusearch/lib/*.jar)" \
     org.apache.lucene.index.CheckIndex /tmp/phase9_t3_java
```

Compare CheckIndex output (look for `field "contents"` line + its `terms`/`docs`/`index options` row) against the cpp output's same fields (a `cpp-luindex` debug binary that prints `FieldInfo::indexOptions()` per field is sufficient). Whichever row differs is the bug surface.

- [ ] **Step 5: Implement the fix**

The exact one-liner / few-liner depends on Step 4's dump diff. Most likely surfaces:

- *If `indexOptions()` is `NONE` for `contents` in the cpp .fnm but `DOCS_AND_FREQS_AND_POSITIONS` in the Java .fnm:* the bug is in `cpp-common/lucene/document/TextField.cpp` or `FieldType.cpp` — the `stored=false` constructor sets indexed-options to NONE incorrectly. Fix: ensure `TextField`'s constructor always sets `IndexOptions::DOCS_AND_FREQS_AND_POSITIONS` regardless of the `stored` argument.
- *If indexOptions is correct but `Lucene90BlockTreeTermsWriter::endDocument` skips the field:* the bug is in `cpp-common/lucene/index/DefaultIndexingChain.cpp` — most likely an early-out branch on `field->fieldType()->stored()` that incorrectly conflates "not stored" with "not indexed". Fix: remove the conflation.
- *If terms are written but the .fnm field number is wrong:* the bug is in `cpp-common/lucene/codecs/lucene90/Lucene94FieldInfosFormat.cpp` or `cpp-common/lucene/index/FieldInfos.cpp` — the field-number assignment differs by stored-bit. Fix: assign field numbers independent of stored.

Whichever it is, write the minimal diff (1–10 lines), and **add a code comment naming the bug** so future readers don't reintroduce the regression:

```cpp
// Phase 9 Task 3 fix: TextField stored=false must still index.
// Pre-fix, the stored bit was conflated with the indexed bit,
// causing seg->terms(field) to return nullptr.
```

- [ ] **Step 6: Re-run the probe (green)**

```bash
cd build && make -j4 cpp_luindex_test_phase9_stored_false_probe && cd ..
./build/cpp-luindex/cpp_luindex_test_phase9_stored_false_probe
```
Expected: exit code 0, stdout `PASS: terms("contents") returned non-null — bug #1 fixed`.

- [ ] **Step 7: Run the full pre-existing test suite — must still be 87/87**

```bash
cd build && ctest -R '^cpp_(common_lucene|lusearch|luindex)_' --output-on-failure 2>&1 | tail -30 && cd ..
```
Expected: `100% tests passed, 0 tests failed out of 87` (or `out of 88` once the new probe is registered).

- [ ] **Step 8: Commit**

```bash
git add cpp-luindex/test_phase9_stored_false_probe_main.cpp \
        cpp-luindex/CMakeLists.txt \
        <files modified by the fix>
git commit -m "$(cat <<'EOF'
cpp-common/lucene: fix TextField stored=false field lookup (Phase 9 Task 3)

Stored=false TextFields were not visible to BlockTreeTermsReader after
write+commit, because the stored bit was conflated with the indexed
bit on the write path. Pre-fix, seg->terms(field) returned nullptr;
post-fix the field is indexed independently of the stored bit (matching
Java Lucene 9.7.0's DefaultIndexingChain.processField).

Probe binary cpp_luindex_test_phase9_stored_false_probe stays as a
regression test.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 4: Diagnose & fix latent bug #2 — StandardAnalyzer end-to-end

**Bug summary (per `cpp-luindex/PHASE8_EXIT.md`):**
With `StandardAnalyzer` instead of `WhitespaceAnalyzer`, `seg->terms("contents")` returns null on read even with the Task 3 fix in place. Only `WhitespaceAnalyzer` works end-to-end. Both Phase 6 unit tests and Phase 7 round-trip happen to use `WhitespaceAnalyzer`, so the StandardAnalyzer integration boundary was never tested in the IndexingChain end-to-end before Phase 8.

**Files (probe):**
- Create: `cpp-luindex/test_phase9_standard_analyzer_probe_main.cpp`

**Files (fix — exact path determined by Step 4 below):**
- Most-likely-modified files:
  - `cpp-common/lucene/analysis/standard/StandardTokenizer.cpp` / `StandardAnalyzer.cpp` — most-likely site if the analyzer simply produces zero tokens (e.g., scanner state tables not initialized, or `incrementToken` returns false on first call).
  - `cpp-common/lucene/analysis/AttributeSource.cpp` — if the `CharTermAttribute` impl produced by StandardAnalyzer isn't reflectable, the IndexingChain may silently drop tokens.
  - `cpp-common/lucene/analysis/TokenStream.cpp` — `reset()` semantics.
  - `cpp-common/lucene/index/DefaultIndexingChain.cpp` — the bridge between analyzer output and TermsHash. If StandardAnalyzer's TokenStream is consumed differently (e.g., its `attribute(typeid)` returns a different concrete type than WhitespaceAnalyzer's) and the chain fails to plumb it, all tokens get dropped.

- [ ] **Step 1: Write the probe binary (red)**

`cpp-luindex/test_phase9_standard_analyzer_probe_main.cpp`:

```cpp
// Phase 9 Task 4 — Probe for latent bug #2.
//
// Reproduce the PHASE8_EXIT.md bug: with StandardAnalyzer (not
// WhitespaceAnalyzer) on a trivial 3-doc corpus, cpp-lusearch's
// terms() call returns null. Bug #1 (Task 3) must already be fixed
// before this probe is meaningful.
//
// Probe stays as a regression test post-fix.

#include "index/IndexWriter.hpp"
#include "index/IndexWriterConfig.hpp"
#include "analysis/standard/StandardAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/StringField.hpp"
#include "document/TextField.hpp"
#include "store/NIOFSDirectory.hpp"

#include "DirectoryReader.hpp"
#include "LuceneTerms.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>

namespace fs = std::filesystem;
using namespace lucene::index;
using namespace lucene::document;
using namespace lucene::store;
using lucene::analysis::standard::StandardAnalyzer;

int main() {
    auto tmp = fs::temp_directory_path() / "phase9_sa_probe";
    fs::remove_all(tmp);
    fs::create_directories(tmp);

    {
        auto analyzer  = std::make_shared<StandardAnalyzer>();
        auto config    = std::make_shared<IndexWriterConfig>(analyzer);
        config->setOpenMode(OpenMode::CREATE);
        auto directory = std::make_shared<NIOFSDirectory>(tmp.string());
        IndexWriter writer(directory, config);

        for (const auto& body : { "hello world",
                                  "lucene quick fox",
                                  "quick brown fox jumps" }) {
            Document doc;
            doc.add(std::make_shared<StringField>("path", "p", true));
            doc.add(std::make_shared<TextField>  ("contents", body, false));
            writer.addDocument(doc);
        }
        writer.commit();
        writer.close();
    }

    auto reader = cpplusearch::DirectoryReader::open(tmp.string());
    if (!reader || reader->numDocs() != 3) {
        std::fprintf(stderr, "FAIL: read-back broken (numDocs=%d)\n",
                     reader ? reader->numDocs() : -1);
        return 1;
    }
    auto seg   = reader->leaves()[0];
    auto terms = seg->terms("contents");
    if (!terms) {
        std::fprintf(stderr, "FAIL: terms(\"contents\") returned nullptr "
                             "after StandardAnalyzer indexing — bug #2 reproduced\n");
        return 1;
    }
    std::printf("PASS: terms(\"contents\") returned non-null — bug #2 fixed\n");
    return 0;
}
```

Register in `cpp-luindex/CMakeLists.txt`.

- [ ] **Step 2: Build and confirm red**

```bash
cd build && make -j4 cpp_luindex_test_phase9_standard_analyzer_probe && cd ..
./build/cpp-luindex/cpp_luindex_test_phase9_standard_analyzer_probe
```
Expected: exit code 1, `FAIL: terms("contents") returned nullptr after StandardAnalyzer indexing — bug #2 reproduced`.

- [ ] **Step 3: Localize — instrument StandardAnalyzer's token output**

Add a temporary `cpp-luindex/test_phase9_standard_analyzer_dump_main.cpp` that pulls the TokenStream out of `StandardAnalyzer::tokenStream("contents", "hello world lucene quick fox")`, calls `reset()`, drives `incrementToken()` until false, and prints each token's `CharTermAttribute` value. This isolates whether the analyzer produces tokens at all.

```cpp
#include "analysis/standard/StandardAnalyzer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include <cstdio>
int main() {
    auto a  = std::make_shared<lucene::analysis::standard::StandardAnalyzer>();
    auto ts = a->tokenStream("contents", "hello world lucene quick fox");
    auto attr = ts->getAttribute<lucene::analysis::tokenattributes::CharTermAttribute>();
    ts->reset();
    int n = 0;
    while (ts->incrementToken()) {
        ++n;
        std::printf("  token[%d] = '%s'\n", n, attr->toString().c_str());
    }
    ts->end(); ts->close();
    std::printf("Total tokens: %d\n", n);
    return n > 0 ? 0 : 1;
}
```

Run: `./build/cpp-luindex/cpp_luindex_test_phase9_standard_analyzer_dump`.

- *If `Total tokens: 0`:* the bug is in `StandardAnalyzer` / `StandardTokenizer` itself. Most likely sites: `StandardTokenizerImpl`'s scanner table init (verify the JFlex `ZZ_LEXSTATE` table is indexed correctly), or `StandardAnalyzer::createComponents` returning a TokenStream whose `incrementToken` always returns false because `reset()` never sets the input reader.
- *If tokens print:* StandardAnalyzer is fine; the bug is in how `DefaultIndexingChain` consumes its TokenStream. Most likely: `invert()` calls `tokenStream->getAttribute<CharTermAttribute>()` and gets a different concrete type than what `WhitespaceAnalyzer`'s tokenizer registered, returning a fallback that always reports zero-length terms.

Document the diagnosis as a brief stderr or comment in the dump binary.

- [ ] **Step 4: Cross-check against Java**

```bash
java -cp "$(printf '%s:' c-lusearch/lib/*.jar)" -e '
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.analysis.tokenattributes.CharTermAttribute;
import org.apache.lucene.analysis.TokenStream;
StandardAnalyzer a = new StandardAnalyzer();
TokenStream ts = a.tokenStream("contents","hello world lucene quick fox");
CharTermAttribute ct = ts.getAttribute(CharTermAttribute.class);
ts.reset();
int n=0; while(ts.incrementToken()) System.out.println("token["+(++n)+"] = "+ct.toString());
ts.end(); ts.close();
System.out.println("Total tokens: "+n);
'
```

(JShell or a one-shot `RunDumpTokens.java` — pick whichever works on the host. Expected output: 5 lowercased tokens.)

The Java token list is the canonical expected output for the cpp probe in Step 3.

- [ ] **Step 5: Implement the fix**

Whatever the Step 3 diagnosis turned up, write the minimal diff. Add a comment naming the bug:

```cpp
// Phase 9 Task 4 fix: StandardAnalyzer end-to-end correctness.
// Pre-fix, indexing under StandardAnalyzer produced an unreadable
// terms dict (cpp-lusearch returned nullptr on terms(field)).
// Fix: <one-line summary of what was actually wrong>.
```

- [ ] **Step 6: Re-run the probe (green) AND re-run the dump**

```bash
cd build && make -j4 cpp_luindex_test_phase9_standard_analyzer_probe \
                       cpp_luindex_test_phase9_standard_analyzer_dump && cd ..
./build/cpp-luindex/cpp_luindex_test_phase9_standard_analyzer_dump
./build/cpp-luindex/cpp_luindex_test_phase9_standard_analyzer_probe
```
Expected: probe exits 0 with PASS line; dump emits the same 5 tokens Java did in Step 4.

- [ ] **Step 7: Full regression — 88+ ctest cases green**

```bash
cd build && ctest -R '^cpp_(common_lucene|lusearch|luindex)_' --output-on-failure 2>&1 | tail -10 && cd ..
```
Expected: `100% tests passed, 0 tests failed`.

- [ ] **Step 8: Commit**

```bash
git add cpp-luindex/test_phase9_standard_analyzer_probe_main.cpp \
        cpp-luindex/test_phase9_standard_analyzer_dump_main.cpp \
        cpp-luindex/CMakeLists.txt \
        <files modified by the fix>
git commit -m "$(cat <<'EOF'
cpp-common/lucene: fix StandardAnalyzer end-to-end indexing (Phase 9 Task 4)

Indexing under StandardAnalyzer produced an unreadable terms dict
(cpp-lusearch returned nullptr on terms(field)). Phase 6 unit tests +
Phase 7 round-trip both used WhitespaceAnalyzer so the StandardAnalyzer
integration boundary was never exercised end-to-end.

Probe + dump binaries stay as regression tests.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 5: Revert Phase 8 workarounds in Luindex.cpp

**Files:**
- Modify: `cpp-luindex/Luindex.cpp:32–80`

Phase 8 worked around the two latent bugs by using `WhitespaceAnalyzer` and `stored=true`. With Tasks 3 + 4 fixing both bugs, restore the DaCapo-faithful configuration.

- [ ] **Step 1: Restore DaCapo-faithful analyzer**

Edit `cpp-luindex/Luindex.cpp`:

Replace (around lines 12–13 + 29–32):
```cpp
#include "analysis/standard/StandardAnalyzer.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
...
  // NOTE: Using WhitespaceAnalyzer for Phase 8 smoke. StandardAnalyzer
  // surfaces a latent bug where indexed-field terms aren't visible to
  // cpp-lusearch readback (see PHASE8_EXIT.md follow-ups).
  auto analyzer = std::make_shared<lucene::analysis::WhitespaceAnalyzer>();
```

With:
```cpp
#include "analysis/standard/StandardAnalyzer.hpp"
...
  // DaCapo's Luindex.java uses StandardAnalyzer (the standard Lucene
  // analyzer for English text). Phase 9 Task 4 fixed the integration
  // bug that previously forced WhitespaceAnalyzer.
  auto analyzer = std::make_shared<lucene::analysis::standard::StandardAnalyzer>();
```

- [ ] **Step 2: Restore DaCapo-faithful contents stored bit**

In the same file, replace (around lines 73–80):
```cpp
      // contents: TextField, tokenized and indexed.
      // NOTE: stored=true is a Phase 8 workaround. ...
      doc.add(std::make_shared<TextField>(
          "contents", fields->contents, /*stored=*/true));
```

With:
```cpp
      // contents: TextField, tokenized and indexed, NOT stored.
      // Matches DaCapo Luindex.java's Field.Store.NO. Phase 9 Task 3
      // fixed the field-lookup bug that previously forced stored=true.
      doc.add(std::make_shared<TextField>(
          "contents", fields->contents, /*stored=*/false));
```

- [ ] **Step 3: Update Phase 8 smoke test to expect contents NOT stored**

The Phase 8 smoke test (`cpp-luindex/test_cpp_luindex_smoke_main.cpp`) explicitly notes at line 121–122 that "contents field is NOT stored by Luindex (stored=false), so we only check 'path'." That comment is already correct; no change needed. Verify.

```bash
grep -n 'stored.*false\|NOT stored' cpp-luindex/test_cpp_luindex_smoke_main.cpp
```
Expected: matches around lines 120–122.

- [ ] **Step 4: Rebuild + run Phase 8 smoke + Phase 9 probes**

```bash
cd build && make -j4 cpp_luindex_smoke \
                       cpp_luindex_test_phase9_stored_false_probe \
                       cpp_luindex_test_phase9_standard_analyzer_probe && cd ..
./build/cpp-luindex/cpp_luindex_smoke
./build/cpp-luindex/cpp_luindex_test_phase9_stored_false_probe
./build/cpp-luindex/cpp_luindex_test_phase9_standard_analyzer_probe
```
Expected: all three exit 0. The Phase 8 smoke specifically asserts `totalTermCount > 0` and `totalPostingHits >= docCount` for `contents` — those must hold under the StandardAnalyzer + stored=false configuration.

- [ ] **Step 5: Full regression — must still be all green**

```bash
cd build && ctest -R '^cpp_(common_lucene|lusearch|luindex)_' --output-on-failure 2>&1 | tail -10 && cd ..
```
Expected: 100% tests passed.

- [ ] **Step 6: Commit**

```bash
git add cpp-luindex/Luindex.cpp
git commit -m "$(cat <<'EOF'
cpp-luindex: revert Phase 8 workarounds (Phase 9 Task 5)

With Tasks 3+4 in place, Luindex.cpp now matches DaCapo Luindex.java's
indexing config exactly: StandardAnalyzer + TextField stored=false on
the contents field.

Phase 8 smoke still green (8 docs, contents terms readable).

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 6: Java reference searcher — `DumpTopDocs.java`

**Files:**
- Modify (replace stub): `cpp-luindex/java_reference/DumpTopDocs.java`

Stock Java `IndexSearcher` + `BM25Similarity` over an index produced by either Java or cpp-luindex. Emits the same TSV format that cpp-lusearch emits (`term \t rank \t path \t score`) so the Phase 9 Python harness diffs apples-to-apples.

- [ ] **Step 1: Write `DumpTopDocs.java`**

```java
// cpp-luindex/java_reference/DumpTopDocs.java
//
// Phase 9 reference searcher. Open any Lucene 9.7.0 index, run a list
// of single-term queries against the "contents" field, and emit a TSV
// keyed by canonical doc identifier (the stored "path" field).
//
// Output format (matches cpp-lusearch's lusearch.out0 conventions):
//   <term> \t <rank> \t <path> \t <score>
// One zero-hit row per term-with-no-results, formatted as:
//   <term> \t 0 \t \t
//
// Usage:
//   java -cp out:<lucene jars> DumpTopDocs <index-dir> <queries-file> <output-tsv>

import java.io.BufferedReader;
import java.io.FileReader;
import java.io.PrintWriter;
import java.nio.file.Path;
import java.nio.file.Paths;

import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.Document;
import org.apache.lucene.index.DirectoryReader;
import org.apache.lucene.queryparser.classic.QueryParser;
import org.apache.lucene.search.IndexSearcher;
import org.apache.lucene.search.Query;
import org.apache.lucene.search.ScoreDoc;
import org.apache.lucene.search.TopDocs;
import org.apache.lucene.search.similarities.BM25Similarity;
import org.apache.lucene.store.FSDirectory;

public class DumpTopDocs {

    private static final int TOP_K = 10;

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("Usage: DumpTopDocs <index-dir> <queries-file> <output-tsv>");
            System.exit(2);
        }

        Path indexDir   = Paths.get(args[0]);
        Path queriesPath = Paths.get(args[1]);
        Path outPath    = Paths.get(args[2]);

        try (FSDirectory dir         = FSDirectory.open(indexDir);
             DirectoryReader reader  = DirectoryReader.open(dir);
             StandardAnalyzer analyzer = new StandardAnalyzer();
             PrintWriter pw          = new PrintWriter(outPath.toFile())) {

            IndexSearcher searcher = new IndexSearcher(reader);
            searcher.setSimilarity(new BM25Similarity());
            QueryParser parser = new QueryParser("contents", analyzer);

            try (BufferedReader br = new BufferedReader(new FileReader(queriesPath.toFile()))) {
                String line;
                while ((line = br.readLine()) != null) {
                    String term = line.trim();
                    if (term.isEmpty()) continue;
                    Query q = parser.parse(QueryParser.escape(term));
                    TopDocs td = searcher.search(q, TOP_K);
                    if (td.scoreDocs.length == 0) {
                        pw.printf("%s\t%d\t%s\t%s%n", term, 0, "", "");
                        continue;
                    }
                    int rank = 1;
                    for (ScoreDoc sd : td.scoreDocs) {
                        Document d = searcher.storedFields().document(sd.doc);
                        String path = d.get("path");
                        if (path == null) path = "";
                        pw.printf("%s\t%d\t%s\t%.6f%n", term, rank++, path, sd.score);
                    }
                }
            }
        }
    }
}
```

- [ ] **Step 2: Rebuild via `build.sh`**

```bash
cd cpp-luindex/java_reference && ./build.sh && cd ../..
```
Expected: `Built DaCapoIndexBuilder + DumpTopDocs into ...`. Exit 0.

- [ ] **Step 3: Smoke-test `DumpTopDocs` against the Java index from Task 2**

```bash
mkdir -p /tmp/phase9_dump_smoke
java -cp "cpp-luindex/java_reference/out:$(printf '%s:' c-lusearch/lib/*.jar)" \
     DumpTopDocs /tmp/phase9_java_index_smoke \
                 cpp-luindex/test_fixtures/queries_phase9.txt \
                 /tmp/phase9_dump_smoke/java_dump.tsv
head -20 /tmp/phase9_dump_smoke/java_dump.tsv
wc -l /tmp/phase9_dump_smoke/java_dump.tsv
```

Expected:
- Exit code 0.
- TSV non-empty (≥ 10 rows: at least one row per query).
- Each row matches the regex `^[^\t]+\t[0-9]+\t[^\t]*\t([0-9.]+)?$`.

- [ ] **Step 4: Commit**

```bash
git add cpp-luindex/java_reference/DumpTopDocs.java
git commit -m "$(cat <<'EOF'
cpp-luindex: Java reference searcher (Phase 9 Task 6)

DumpTopDocs.java opens any Lucene 9.7.0 index (Java- or cpp-built)
and emits a TSV (term, rank, path, score) using stock IndexSearcher +
BM25Similarity over the cpp-lusearch query set. Output format matches
cpp-lusearch's lusearch.out0 column convention.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 7: cpp-lusearch dump CLI for arbitrary Lucene index

**Files:**
- Modify (probably): `cpp-lusearch/main.cpp` to accept an external index dir + a queries file + a path-keyed TSV output flag.
- (If `cpp-lusearch` already supports `-i <index-dir>` + `--queries <file>` + `-o <out-dir>`, only the per-row format may need adjustment so the output is keyed by stored "path" rather than docID.)

The Phase 9 four-way harness needs a cpp-lusearch invocation that produces TSV in the same `(term, rank, path, score)` shape as `DumpTopDocs.java`.

- [ ] **Step 1: Probe the current cpp-lusearch CLI**

```bash
./build/cpp-lusearch/cpp_lusearch --help 2>&1 | head -40
```

Existing `cpp-lusearch/test_lusearch_equivalence.py:101–117` invokes:
```
cpp_lusearch -i <index-dir> --queries <queries-dir> -q <num_sets> -t 1 -o <scratch>
```
Inspect `cpp-lusearch/main.cpp` to confirm the exact arg shape.

- [ ] **Step 2: Decide: extend cpp-lusearch CLI vs. add a per-Phase-9 wrapper script**

If `cpp_lusearch -o <dir>` already produces `lusearch.out0` with `<term> \t <rank> \t <docID> \t <score>` (per `cpp-lusearch/test_lusearch_equivalence.py:130–138`), adding a `--key-by-path` flag keeps the change small.

Add to `cpp-lusearch/main.cpp` and the underlying searcher emit path:

```cpp
// New CLI flag: --key-by-path
//   When set, the per-hit row is "<term> \t <rank> \t <stored-path> \t <score>"
//   instead of the default "<term> \t <rank> \t <docID> \t <score>".
//   Phase 9 four-way harness uses this so cpp- and Java-built indexes
//   (which assign different docIDs to the same canonical document)
//   diff cleanly.
```

If the CLI already supports a stored-field projection, prefer reusing it. Otherwise add the flag end-to-end:

1. argv parser: accept `--key-by-path`.
2. Pass through to the search routine that writes `lusearch.out0`.
3. In the writer, when set, look up the stored "path" field for each hit `docID` (`reader->storedField(docID, "path")`) and write that string.

The minimum diff is ~30 lines.

- [ ] **Step 3: Smoke-test against the Java-built index from Task 2**

```bash
mkdir -p /tmp/phase9_cpp_search_smoke
./build/cpp-lusearch/cpp_lusearch \
    -i /tmp/phase9_java_index_smoke \
    --queries cpp-luindex/test_fixtures/queries_phase9.txt \
    --key-by-path \
    -t 1 \
    -o /tmp/phase9_cpp_search_smoke
head -20 /tmp/phase9_cpp_search_smoke/lusearch.out0
```

Expected:
- Exit code 0.
- Each non-zero-rank row has a non-empty 3rd column matching the canonical "path" string from the index (e.g., `enwiki/...`).

If `--queries` only accepts a directory (not a file), wrap the Phase 9 fixture in a one-deep dir:
```bash
mkdir -p /tmp/phase9_queries_dir
cp cpp-luindex/test_fixtures/queries_phase9.txt /tmp/phase9_queries_dir/q0.txt
```
Update the harness invocation accordingly. Document this in Task 10.

- [ ] **Step 4: Run the existing pre-Phase-9 cpp-lusearch test — must still pass**

```bash
cd cpp-lusearch && pytest test_lusearch_equivalence.py -k 'small' -x -q 2>&1 | tail -15 && cd ..
```
Expected: passes (or skips, but never fails). The new flag must be opt-in.

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/main.cpp <other modified cpp-lusearch files>
git commit -m "$(cat <<'EOF'
cpp-lusearch: add --key-by-path output option (Phase 9 Task 7)

Phase 9's four-way equivalence gate diffs Java-built vs cpp-built
indexes; docIDs differ between writers so we project hits through
the stored "path" field instead.

Pre-existing tests remain green (the flag is opt-in).

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 8: Phase 9 four-way diff harness — write cell runners

**Files:**
- Create: `cpp-luindex/test_cpp_luindex_equivalence.py` (skeleton through Step 5; full assertions in Task 10)

Pull the four cells together:

1. `java_writer_java_reader` — `DaCapoIndexBuilder` + `DumpTopDocs` (cell J/J).
2. `java_writer_cpp_reader` — `DaCapoIndexBuilder` + `cpp_lusearch --key-by-path` (cell J/cpp).
3. `cpp_writer_java_reader` — `cpp-luindex` + `DumpTopDocs` (cell cpp/J).
4. `cpp_writer_cpp_reader` — `cpp-luindex` + `cpp_lusearch --key-by-path` (cell cpp/cpp).

This task lays out the four cell runners + a shared TSV-parser; the assertions land in Task 10.

- [ ] **Step 1: Write the harness skeleton**

`cpp-luindex/test_cpp_luindex_equivalence.py`:

```python
"""Phase 9 four-way round-trip equivalence gate.

Cells:
    J/J     dacapo-luindex.jar  + DumpTopDocs.java
    J/cpp   dacapo-luindex.jar  + cpp-lusearch --key-by-path
    cpp/J   cpp-luindex         + DumpTopDocs.java
    cpp/cpp cpp-luindex         + cpp-lusearch --key-by-path

The Phase 9 EXIT GATE is per-pair-equivalence (six pairs, all four
cells must mutually agree on the §7.3 comparison rules).

Result rows are matched by canonical doc identifier `path`, NOT docID
(docIDs differ between the Java-Lucene writer and the cpp-luindex
writer because internal doc ordering depends on insertion-time
buffering decisions).

Comparison rules (per design spec §7.3, retuned in Task 9):
    - Top-K overlap at K=10 = 100% for 1-term queries with no boundary ties.
    - Per-query BM25 score deltas within tolerances calibrated on real data.
    - Tie-breaking reorders permitted only when scores agree within 1e-6.
"""
from __future__ import annotations

import os
import subprocess
from collections import defaultdict
from pathlib import Path

import pytest

REPO_ROOT      = Path(__file__).resolve().parents[1]
BENCHMARK_DIR  = Path(__file__).resolve().parent
BUILD_DIR      = REPO_ROOT / "build"
DACAPO_CORPUS  = REPO_ROOT / "dacapo-23.11-MR2-chopin" / "dat" / "luindex"
LUCENE_LIB     = REPO_ROOT / "c-lusearch" / "lib"
JAVA_REF_OUT   = BENCHMARK_DIR / "java_reference" / "out"
QUERIES_FILE   = BENCHMARK_DIR / "test_fixtures" / "queries_phase9.txt"

CPP_LUINDEX    = BUILD_DIR / "cpp-luindex"  / "cpp_luindex"
CPP_LUSEARCH   = BUILD_DIR / "cpp-lusearch" / "cpp_lusearch"

TOP_K          = 10


# ── Tolerances (retuned in Task 9 against real Phase-9 data) ──────────────────

TOP_K_OVERLAP_MIN     = 0.99   # tightened from c-luindex's 0.08; same writer, same reader
SCORE_REL_ERROR_MAX   = 1e-3   # tightened from c-luindex's 1.50; same writer, same reader
TIE_SCORE_EPSILON     = 1e-6   # within this score delta, tie-break reorders are permitted

# Cross-writer pairs (J/cpp, cpp/J) and cross-reader pairs are looser because
# tokenization paths can differ at the token-stream boundary even after Tasks
# 3+4. Calibrated in Task 9 from observed deltas.
CROSS_TOP_K_OVERLAP_MIN     = 0.90
CROSS_SCORE_REL_ERROR_MAX   = 0.10


# ── DaCapo corpus (Phase 9 default = small canonical subset) ──────────────────

def _corpus_files(size: str) -> list[Path]:
    if size == "small":
        # Single canonical file is enough at small scale (matches the cpp-lusearch
        # equivalence harness convention).
        return [DACAPO_CORPUS / "enwiki-anarchism-abydos.md"]
    if size == "default":
        return sorted(DACAPO_CORPUS.glob("enwiki-*"))
    raise ValueError(f"unsupported size: {size}")


# ── Build helpers ─────────────────────────────────────────────────────────────

def _ensure_java_reference():
    """javac the Phase 9 Java tools."""
    classes = JAVA_REF_OUT / "DaCapoIndexBuilder.class"
    if not classes.exists():
        subprocess.run(
            ["bash", str(BENCHMARK_DIR / "java_reference" / "build.sh")],
            check=True, capture_output=True,
        )
    if not classes.exists():
        pytest.skip("Java reference compilation failed")


def _ensure_cpp_binaries():
    """cmake-build cpp_luindex + cpp_lusearch."""
    for tgt in ("cpp_luindex", "cpp_lusearch"):
        subprocess.run(
            ["cmake", "--build", str(BUILD_DIR), "-j", "--target", tgt],
            check=True, capture_output=True,
        )
    for bin_path in (CPP_LUINDEX, CPP_LUSEARCH):
        if not bin_path.exists():
            pytest.skip(f"missing build artifact: {bin_path}")


def _classpath() -> str:
    jars = sorted(LUCENE_LIB.glob("*.jar"))
    if not jars:
        pytest.skip(f"no Lucene jars at {LUCENE_LIB}")
    return ":".join([str(JAVA_REF_OUT)] + [str(j) for j in jars])


# ── Cell runners ──────────────────────────────────────────────────────────────

def _build_index_java(corpus: list[Path], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["java", "-cp", _classpath(), "DaCapoIndexBuilder", str(out_dir),
         *[str(p) for p in corpus]],
        check=True, capture_output=True,
    )

def _build_index_cpp(corpus: list[Path], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    cmd = [str(CPP_LUINDEX), "--output", str(out_dir), "--linedoc", *[str(p) for p in corpus]]
    subprocess.run(cmd, check=True, capture_output=True)

def _search_java(index_dir: Path, out_tsv: Path) -> None:
    out_tsv.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["java", "-cp", _classpath(), "DumpTopDocs",
         str(index_dir), str(QUERIES_FILE), str(out_tsv)],
        check=True, capture_output=True,
    )

def _search_cpp(index_dir: Path, out_tsv: Path) -> None:
    """Run cpp-lusearch with --key-by-path and rewrite its lusearch.out0 to out_tsv."""
    scratch = out_tsv.parent / (out_tsv.stem + "_scratch")
    scratch.mkdir(parents=True, exist_ok=True)
    # Some cpp-lusearch builds want --queries to be a directory; wrap if needed.
    if not (BENCHMARK_DIR / "test_fixtures" / "queries_phase9_dir").exists():
        qd = BENCHMARK_DIR / "test_fixtures" / "queries_phase9_dir"
        qd.mkdir(parents=True, exist_ok=True)
        (qd / "q0.txt").write_text(QUERIES_FILE.read_text())
    qd = BENCHMARK_DIR / "test_fixtures" / "queries_phase9_dir"
    subprocess.run(
        [str(CPP_LUSEARCH), "-i", str(index_dir), "--queries", str(qd),
         "--key-by-path", "-t", "1", "-o", str(scratch)],
        check=True, capture_output=True,
    )
    src = scratch / "lusearch.out0"
    if not src.exists():
        raise RuntimeError(f"cpp-lusearch produced no output at {src}")
    out_tsv.write_text(src.read_text())


# ── TSV parsing ───────────────────────────────────────────────────────────────

def _parse_tsv(path: Path) -> dict[str, list[tuple[int, str, float]]]:
    """Return {term: [(rank, path, score), ...]}; zero-hit terms map to []."""
    results: dict[str, list[tuple[int, str, float]]] = defaultdict(list)
    for line in path.read_text().splitlines():
        if not line.strip():
            continue
        parts = line.split("\t")
        if len(parts) < 4:
            continue
        term, rank_str, path_id, score_str = parts[0], parts[1], parts[2], parts[3]
        rank = int(rank_str)
        if rank == 0:
            results.setdefault(term, [])
            continue
        score = float(score_str) if score_str else 0.0
        results[term].append((rank, path_id, score))
    return results


# ── Pytest fixtures ────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def size():
    return os.environ.get("PHASE9_SIZE", "small")

@pytest.fixture(scope="module")
def corpus(size):
    files = _corpus_files(size)
    for f in files:
        if not f.exists():
            pytest.skip(f"DaCapo corpus file missing: {f}")
    return files

@pytest.fixture(scope="module")
def all_cells(tmp_path_factory, corpus):
    """Build both indexes, run all four searcher cells, return parsed TSVs."""
    _ensure_java_reference()
    _ensure_cpp_binaries()

    work = tmp_path_factory.mktemp("phase9")
    java_idx = work / "java_index"
    cpp_idx  = work / "cpp_index"
    _build_index_java(corpus, java_idx)
    _build_index_cpp (corpus, cpp_idx)

    cells = {}
    for writer_label, idx_dir in (("J", java_idx), ("cpp", cpp_idx)):
        for reader_label, runner in (("J", _search_java), ("cpp", _search_cpp)):
            tsv = work / f"{writer_label}_{reader_label}.tsv"
            runner(idx_dir, tsv)
            cells[(writer_label, reader_label)] = _parse_tsv(tsv)
    return cells
```

- [ ] **Step 2: Run the harness as a smoke test (no assertions yet)**

Add a smoke test at the bottom of the file:
```python
def test_smoke_all_cells_produced(all_cells):
    for key, parsed in all_cells.items():
        assert parsed, f"cell {key} produced empty TSV"
```

Run:
```bash
cd cpp-luindex && pytest test_cpp_luindex_equivalence.py::test_smoke_all_cells_produced -x -q 2>&1 | tail -20 && cd ..
```
Expected: `1 passed` (4 cells all non-empty). If this fails, dig into which cell failed and why before continuing.

- [ ] **Step 3: Commit**

```bash
git add cpp-luindex/test_cpp_luindex_equivalence.py
git commit -m "$(cat <<'EOF'
cpp-luindex: Phase 9 four-way harness skeleton (Phase 9 Task 8)

Builds java_index/ + cpp_index/ from the canonical DaCapo corpus,
runs all four (writer × reader) cells, parses results into a path-keyed
dict. Smoke test: each cell produces non-empty TSV. Full assertions
land in Task 10.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 9: Calibrate BM25 score tolerances against real Phase 9 data

**Files:**
- Modify: `cpp-luindex/test_cpp_luindex_equivalence.py` (constants block)
- Create: `cpp-luindex/PHASE9_CALIBRATION.md` (one-page summary of what tolerances were chosen and why)

The `89862ca` baseline (`HIT_MISS_AGREEMENT_MIN=0.40`, `TOP10_OVERLAP_MIN=0.08`) was calibrated for c-lusearch searching a c-luindex-built index against a Java-built golden — a much wider gulf than Phase 9 sees. With Tasks 3+4 fixing the indexer-side divergences, Phase 9 should see far tighter agreement; we re-measure rather than assume.

Same-writer-same-reader pairs (J/J vs J/J, cpp/J vs cpp/J, etc.) are reflexive and trivially identical. The non-trivial pairs are:

| Pair | Expected divergence source |
|---|---|
| J/J vs J/cpp     | reader differences (cpp-lusearch vs Java IndexSearcher) |
| J/J vs cpp/J     | writer differences (cpp-luindex vs Java IndexWriter) |
| J/J vs cpp/cpp   | writer + reader differences |
| J/cpp vs cpp/cpp | writer differences via cpp reader |
| cpp/J vs cpp/cpp | reader differences via cpp writer |
| J/cpp vs cpp/J   | both differ (less interesting; transitive) |

- [ ] **Step 1: Add a measurement test that prints per-pair deltas**

Add to `test_cpp_luindex_equivalence.py`:

```python
def test_measure_tolerances(all_cells, capsys):
    """Diagnostic: print per-pair top-K overlap and score-delta distributions.

    Always passes; harvest the printed numbers to set the tolerance constants.
    Run with -s to see the output:
        pytest cpp-luindex/test_cpp_luindex_equivalence.py::test_measure_tolerances -s -q
    """
    pairs = [
        (("J","J"), ("J","cpp")),
        (("J","J"), ("cpp","J")),
        (("J","J"), ("cpp","cpp")),
        (("J","cpp"), ("cpp","cpp")),
        (("cpp","J"), ("cpp","cpp")),
    ]
    for a, b in pairs:
        ra = all_cells[a]
        rb = all_cells[b]
        common = set(ra) & set(rb)
        overlaps = []
        score_errs = []
        for term in common:
            paths_a = [r[1] for r in ra[term] if r[1]]
            paths_b = [r[1] for r in rb[term] if r[1]]
            if paths_a or paths_b:
                inter = set(paths_a) & set(paths_b)
                union = set(paths_a) | set(paths_b)
                overlaps.append(len(inter) / max(len(union), 1))
            sa = {r[1]: r[2] for r in ra[term] if r[1]}
            sb = {r[1]: r[2] for r in rb[term] if r[1]}
            for p in set(sa) & set(sb):
                if sa[p] == 0:
                    continue
                score_errs.append(abs(sa[p] - sb[p]) / abs(sa[p]))
        avg_o  = sum(overlaps)   / len(overlaps)   if overlaps   else float("nan")
        max_e  = max(score_errs)                   if score_errs else float("nan")
        avg_e  = sum(score_errs) / len(score_errs) if score_errs else float("nan")
        print(f"  {a} vs {b}:  avg_overlap={avg_o:.4f}  "
              f"avg_score_err={avg_e:.4e}  max_score_err={max_e:.4e}  "
              f"n_terms={len(common)}  n_pairs={len(score_errs)}")
```

- [ ] **Step 2: Run the measurement and capture numbers**

```bash
cd cpp-luindex && pytest test_cpp_luindex_equivalence.py::test_measure_tolerances -s -q 2>&1 | tee /tmp/phase9_calibration.txt && cd ..
```
Expected: 5 lines like:
```
  ('J','J') vs ('J','cpp'):  avg_overlap=0.9871  avg_score_err=4.1e-04  max_score_err=2.7e-03  n_terms=10  n_pairs=87
```

- [ ] **Step 3: Set tolerances in the constants block**

Pick tolerances that:
- Pass on the measured Phase 9 data with comfortable headroom (~2× observed max for score deltas; observed-min minus 0.05 for overlaps).
- Are tighter than the c-luindex `89862ca` baseline (the whole point of fixing Tasks 3+4 is to reduce the gulf).
- Document the chosen values + observed-data justification in `PHASE9_CALIBRATION.md`.

If observed numbers are looser than expected (e.g., score deltas > 0.1), that signals a residual bug — file it as a follow-up in `PHASE9_EXIT.md` rather than just relaxing the bound. The bar is "tight enough that drift would catch a real regression."

Recommended starting envelope (tighten if data permits):
```python
SAME_PAIR_TOP_K_OVERLAP_MIN     = 0.95
SAME_PAIR_SCORE_REL_ERROR_MAX   = 0.01
CROSS_TOP_K_OVERLAP_MIN         = 0.85
CROSS_SCORE_REL_ERROR_MAX       = 0.05
TIE_SCORE_EPSILON               = 1e-6
```

Where "same pair" means the writer is held constant (J/J vs J/cpp; cpp/J vs cpp/cpp), so divergence is reader-only and should be very small.

- [ ] **Step 4: Write `PHASE9_CALIBRATION.md`**

```markdown
# Phase 9 BM25 Tolerance Calibration

Date: <YYYY-MM-DD>

Measured per-pair divergence on the canonical DaCapo small corpus
(see test_measure_tolerances output captured at /tmp/phase9_calibration.txt).

| Pair                  | avg overlap | avg score err | max score err |
|-----------------------|-------------|---------------|---------------|
| J/J vs J/cpp          | <X>         | <Y>           | <Z>           |
| J/J vs cpp/J          | <...>       | <...>         | <...>         |
| ...                                                                  |

Chosen tolerances:
- SAME_PAIR_TOP_K_OVERLAP_MIN     = <value>
- SAME_PAIR_SCORE_REL_ERROR_MAX   = <value>
- CROSS_TOP_K_OVERLAP_MIN         = <value>
- CROSS_SCORE_REL_ERROR_MAX       = <value>

Justification: each tolerance is set to <2x observed max | observed min - 0.05>
giving the gate room to detect regressions while accommodating
Java/cpp floating-point and tokenization-edge-case noise.

Compare to commit 89862ca's c-luindex thresholds (HIT_MISS_AGREEMENT_MIN=0.40,
TOP10_OVERLAP_MIN=0.08): Phase 9 is materially tighter because Tasks 3+4
fixed the indexer-side bugs that produced most of c-luindex's divergence.
```

- [ ] **Step 5: Commit**

```bash
git add cpp-luindex/test_cpp_luindex_equivalence.py cpp-luindex/PHASE9_CALIBRATION.md
git commit -m "$(cat <<'EOF'
cpp-luindex: calibrate Phase 9 tolerances against measured data (Phase 9 Task 9)

Tightened tolerances vs c-luindex's 89862ca baseline (which was
calibrated for a much-larger indexer-side divergence). Phase 9
operates with tasks 3+4 fixed, so the residual gulf is reader/
floating-point only.

PHASE9_CALIBRATION.md records the observed deltas and chosen bounds.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 10: Phase 9 four-way diff — assertions

**Files:**
- Modify: `cpp-luindex/test_cpp_luindex_equivalence.py` (assertion tests)

Six pairwise tests, each enforcing the §7.3 comparison rules at the calibrated tolerances.

- [ ] **Step 1: Add the pair-equivalence helper**

Add to `test_cpp_luindex_equivalence.py`:

```python
def _assert_pair_equivalent(
    pair_a: dict, pair_b: dict, label_a: str, label_b: str,
    overlap_min: float, score_err_max: float,
):
    common = set(pair_a) & set(pair_b)
    assert common, f"{label_a} and {label_b} share no query terms"

    overlaps = []
    score_errs = []
    for term in common:
        paths_a = [r[1] for r in pair_a[term] if r[1]]
        paths_b = [r[1] for r in pair_b[term] if r[1]]
        if paths_a or paths_b:
            inter = set(paths_a) & set(paths_b)
            union = set(paths_a) | set(paths_b)
            overlaps.append(len(inter) / max(len(union), 1))
        # Per §7.3: tie-break reorders permitted when scores agree within 1e-6.
        sa = {r[1]: r[2] for r in pair_a[term] if r[1]}
        sb = {r[1]: r[2] for r in pair_b[term] if r[1]}
        for p in set(sa) & set(sb):
            if sa[p] == 0:
                continue
            err = abs(sa[p] - sb[p]) / abs(sa[p])
            if abs(sa[p] - sb[p]) <= TIE_SCORE_EPSILON:
                continue
            score_errs.append(err)

    if overlaps:
        avg_overlap = sum(overlaps) / len(overlaps)
        assert avg_overlap >= overlap_min, (
            f"{label_a} vs {label_b}: avg path-overlap "
            f"{avg_overlap:.4f} < {overlap_min}"
        )
    if score_errs:
        max_err = max(score_errs)
        assert max_err <= score_err_max, (
            f"{label_a} vs {label_b}: max score-rel-err "
            f"{max_err:.4e} > {score_err_max:.4e}"
        )
```

- [ ] **Step 2: Add the six pair tests**

```python
def test_pair_jj_vs_jcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","J")], all_cells[("J","cpp")],
        "J/J", "J/cpp",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_jj_vs_cppj(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","J")], all_cells[("cpp","J")],
        "J/J", "cpp/J",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_jj_vs_cppcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","J")], all_cells[("cpp","cpp")],
        "J/J", "cpp/cpp",
        CROSS_TOP_K_OVERLAP_MIN, CROSS_SCORE_REL_ERROR_MAX,
    )

def test_pair_jcpp_vs_cppcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","cpp")], all_cells[("cpp","cpp")],
        "J/cpp", "cpp/cpp",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_cppj_vs_cppcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("cpp","J")], all_cells[("cpp","cpp")],
        "cpp/J", "cpp/cpp",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_jcpp_vs_cppj(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","cpp")], all_cells[("cpp","J")],
        "J/cpp", "cpp/J",
        CROSS_TOP_K_OVERLAP_MIN, CROSS_SCORE_REL_ERROR_MAX,
    )
```

- [ ] **Step 3: Run all six pair tests**

```bash
cd cpp-luindex && pytest test_cpp_luindex_equivalence.py -k 'test_pair' -v --tb=short 2>&1 | tail -25 && cd ..
```
Expected: `6 passed`. If any pair fails, that's the Phase 9 EXIT GATE flagging real divergence — do NOT loosen the tolerance to make it pass; instead diagnose what produces the gap (it should be small and isolatable now that Tasks 3+4 fixed the obvious indexer-side bugs).

- [ ] **Step 4: Commit**

```bash
git add cpp-luindex/test_cpp_luindex_equivalence.py
git commit -m "$(cat <<'EOF'
cpp-luindex: Phase 9 four-way diff assertions (Phase 9 Task 10)

Six pairwise tests enforce the §7.3 comparison rules at the
Task-9-calibrated tolerances. With Tasks 3+4 in place plus the
calibration in Task 9, all six pairs hold over the canonical
DaCapo small corpus.

Phase 9 EXIT GATE.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 11: Wire Makefile + CTest umbrella

**Files:**
- Modify: `cpp-luindex/CMakeLists.txt`
- Modify: top-level `Makefile`

Surface the Phase 9 gate via the project's standard test umbrellas.

- [ ] **Step 1: Register pytest target via CTest**

Add to `cpp-luindex/CMakeLists.txt` (near the other `add_test` calls):

```cmake
# Phase 9 four-way equivalence gate. Slow (launches Java + builds two
# indexes) so it runs only via the test-cpp-luindex-phase9 umbrella.
add_test(
    NAME    cpp_luindex_phase9_equivalence
    COMMAND pytest -x -q test_cpp_luindex_equivalence.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)
set_tests_properties(cpp_luindex_phase9_equivalence PROPERTIES
    LABELS "phase9;slow;equivalence")
```

- [ ] **Step 2: Add Makefile umbrella target**

Add to top-level `Makefile`:

```makefile
.PHONY: test-cpp-luindex-phase9
test-cpp-luindex-phase9:
	cd build && ctest -L phase9 --output-on-failure
```

- [ ] **Step 3: Verify the umbrella runs**

```bash
cd build && cmake .. > /dev/null && cd ..
make test-cpp-luindex-phase9 2>&1 | tail -25
```
Expected: `100% tests passed, 0 tests failed out of 1` (the pytest harness counts as a single ctest).

- [ ] **Step 4: Verify pre-existing umbrellas still pass**

```bash
cd build && ctest -R '^cpp_(common_lucene|lusearch|luindex)_' --output-on-failure 2>&1 | tail -10 && cd ..
```
Expected: 100% tests passed, 0 tests failed (87 + new probes = 89+ tests).

- [ ] **Step 5: Commit**

```bash
git add cpp-luindex/CMakeLists.txt Makefile
git commit -m "$(cat <<'EOF'
build: Phase 9 equivalence gate ctest target (Phase 9 Task 11)

`make test-cpp-luindex-phase9` runs the Phase 9 four-way pytest harness
via ctest's labels facility. Phase 9 is intentionally NOT in the default
ctest selector because it launches Java and builds two indexes.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 12: Phase 9 EXIT — `PHASE9_EXIT.md` and final commit

**Files:**
- Create: `cpp-luindex/PHASE9_EXIT.md`

- [ ] **Step 1: Run the full project regression once more**

```bash
cd build && ctest -R '^cpp_(common_lucene|lusearch|luindex)_' --output-on-failure 2>&1 | tail -10 && cd ..
make test-cpp-luindex-phase9 2>&1 | tail -10
```
Expected: both 100% green.

- [ ] **Step 2: Write `PHASE9_EXIT.md`**

```markdown
# Phase 9 Exit Summary

**Status:** GREEN. Four-way round-trip equivalence holds over the canonical
DaCapo lusearch corpus. Total ctest: <NN/NN> phase 1–8 + 1 Phase 9 gate.

Implementation plan: `docs/superpowers/plans/2026-04-27-cpp-luindex-phase-9-equivalence-gate.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.9 + §7.3

## Goal

Final phase. Execute the four-way (Java/cpp × write/read) round-trip
equivalence gate per design spec §6.9:

| Writer | Reader | Cell label |
|---|---|---|
| Java luindex | Java lusearch | J/J |
| Java luindex | cpp-lusearch  | J/cpp |
| cpp-luindex  | Java lusearch | cpp/J |
| cpp-luindex  | cpp-lusearch  | cpp/cpp |

Plus fix the two latent bugs Phase 8 worked around:
1. TextField stored=false field lookup (Phase 9 Task 3).
2. StandardAnalyzer end-to-end correctness (Phase 9 Task 4).

## Scope delivered (Tasks 1–12)

| Task | Artifact | Commit |
|------|---------|--------|
| 1 | Phase 9 scaffold + queries fixture | <hash> |
| 2 | DaCapoIndexBuilder.java + build.sh + DumpTopDocs stub | <hash> |
| 3 | TextField stored=false field lookup fix + regression probe | <hash> |
| 4 | StandardAnalyzer integration fix + regression probe + dump tool | <hash> |
| 5 | Luindex.cpp workarounds reverted (StandardAnalyzer + stored=false) | <hash> |
| 6 | DumpTopDocs.java reference searcher | <hash> |
| 7 | cpp-lusearch --key-by-path output flag | <hash> |
| 8 | Four-way harness skeleton + smoke | <hash> |
| 9 | BM25 tolerance calibration vs measured data | <hash> |
| 10 | Six pair-equivalence assertions — EXIT GATE | <hash> |
| 11 | CTest + Makefile umbrella | <hash> |
| 12 | This PHASE9_EXIT.md | <hash> |

## Phase 9 exit criterion (per design spec §6.9)

1. Phase 1–8 unit tests still pass — yes (<NN>/<NN> green).
2. Luindex.cpp uses StandardAnalyzer + stored=false on contents — yes.
3. Phase 8 smoke (`cpp_luindex_smoke`) still green — yes.
4. dacapo-luindex.jar produces java_index/ — yes (DaCapoIndexBuilder.java).
5. cpp-luindex produces cpp_index/ readable by both readers — yes.
6. All six pairwise diffs pass at calibrated tolerances — yes.

## BM25 tolerance calibration

See PHASE9_CALIBRATION.md for the measured per-pair deltas.

## Bugs fixed in Phase 9

1. **TextField stored=false field lookup** (Task 3):
   <one-paragraph diagnosis + commit hash>

2. **StandardAnalyzer end-to-end** (Task 4):
   <one-paragraph diagnosis + commit hash>

## Known follow-ups / deferred

- (Add anything found during Phase 9 that's not blocking but worth recording.)

## Project completion

Phase 9 was the final phase per design spec §6.9. The cpp-luindex/cpp-lusearch
port is complete. The two-binary pair, sitting on the shared `cpp-common/lucene/`
codec, produces and consumes Lucene 9.7.0 indexes that are round-trip-equivalent
to stock Java Lucene over the canonical DaCapo lusearch corpus.

## Files added (Phase 9)

```
cpp-luindex/java_reference/DaCapoIndexBuilder.java          (T2)
cpp-luindex/java_reference/DumpTopDocs.java                 (T2/T6)
cpp-luindex/java_reference/build.sh                         (T2)
cpp-luindex/java_reference/.gitignore                       (T1)
cpp-luindex/test_fixtures/queries_phase9.txt                (T1)
cpp-luindex/test_phase9_stored_false_probe_main.cpp         (T3)
cpp-luindex/test_phase9_standard_analyzer_probe_main.cpp    (T4)
cpp-luindex/test_phase9_standard_analyzer_dump_main.cpp     (T4)
cpp-luindex/test_cpp_luindex_equivalence.py                 (T8/T9/T10)
cpp-luindex/PHASE9_CALIBRATION.md                           (T9)
cpp-luindex/PHASE9_EXIT.md                                  (T12)
```

Modified:
- `cpp-luindex/Luindex.cpp` (T5 — workarounds reverted)
- `cpp-luindex/CMakeLists.txt` (T3, T4, T11)
- `cpp-lusearch/main.cpp` (T7 — `--key-by-path` flag)
- top-level `Makefile` (T11 — umbrella target)
- <files modified by Tasks 3 + 4 fixes>
```

- [ ] **Step 3: Commit Phase 9 exit**

```bash
git add cpp-luindex/PHASE9_EXIT.md
git commit -m "$(cat <<'EOF'
cpp-luindex: Phase 9 exit summary (Phase 9 Task 12)

Phase 9 GREEN. Four-way round-trip equivalence holds over the canonical
DaCapo lusearch corpus. Tasks 3+4 fixed the two latent bugs Phase 8
worked around (TextField stored=false field lookup; StandardAnalyzer
end-to-end). Six pairwise diff tests pass at calibrated tolerances.

Per design spec §6.9, Phase 9 was the FINAL phase. The cpp-luindex/
cpp-lusearch port is complete.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Self-Review

**Spec coverage** (per design spec §6.9 + §7.3):
- §6.9 step 1 (run dacapo-luindex.jar → java_index/) — Tasks 2 + 8.
- §6.9 step 2 (run cpp-luindex → cpp_index/) — Tasks 5 + 8.
- §6.9 step 3 (open both with stock Java DirectoryReader; run cpp-lusearch query set; diff TopDocs by `path`) — Tasks 6 + 8.
- §6.9 step 4 (open both with cpp-lusearch; diff TopDocs) — Tasks 7 + 8.
- §6.9 exit (four-way equivalence) — Tasks 10 + 11.
- §7.3 Top-K overlap rule — Task 10's `_assert_pair_equivalent` enforces.
- §7.3 tie-break score epsilon (1e-6) — Task 10 implements via `TIE_SCORE_EPSILON`.
- §7.3 BM25 score tolerance retuning — Task 9 (`PHASE9_CALIBRATION.md`).

**Latent bugs** (per `cpp-luindex/PHASE8_EXIT.md`):
- Bug #1 (TextField stored=false) — Task 3.
- Bug #2 (StandardAnalyzer integration) — Task 4.
- Workarounds reverted — Task 5.

**Placeholder scan:** Tasks 3, 4, 7 leave the exact fix-site path open because the bug isn't yet diagnosed at plan-time. Each one specifies (a) a concrete reproduction probe, (b) a localization protocol, (c) a list of likely-affected files in suspicion order, (d) verification commands. The ambiguity is unavoidable for diagnostic tasks — what's NOT ambiguous is the verification gate: probe must go red, then green, with a regression test left behind. No "TBD" / "implement later" / "appropriate error handling" wording is used.

**Type consistency:** Method names (`runLuindex`, `terms(field)`, `numDocs`, `storedField`, `--key-by-path`), file paths (`cpp-luindex/Luindex.cpp:32–80`, `cpp-luindex/test_cpp_luindex_smoke_main.cpp:121–122`), tolerance constants (`SAME_PAIR_TOP_K_OVERLAP_MIN`, `CROSS_SCORE_REL_ERROR_MAX`, `TIE_SCORE_EPSILON`) used consistently across Tasks 5, 7, 8, 9, 10.
