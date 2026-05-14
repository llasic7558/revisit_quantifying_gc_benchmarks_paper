# Workload Equivalence Validation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add operation counters and allocation profile comparison to all 4 C benchmarks and their Java reference tools, plus create a Java sunflow ray tracer, to prove C benchmarks genuinely replicate Java's work.

**Architecture:** Both C and Java emit a common `workload_stats.json` with semantic operation counters and allocation profiles. New `test_*_workload.py` files compare these side-by-side. JavaSunflow.java closes the sunflow gap by rendering the same scene as C.

**Tech Stack:** Python 3.13+ / pytest, Java 11+, C11, Lucene 9.7 JARs, pure-Java ray tracing.

---

## File Structure

| File | Responsibility |
|------|----------------|
| `benchmarks/conftest.py` | Add: `load_workload_stats()`, `assert_counter_match()`, `generate_allocation_report()` |
| `benchmarks/c-luindex/luindex.h` | Add: workload counter globals, `write_workload_json()` declaration |
| `benchmarks/c-luindex/luindex.c` | Add: `--workload-stats` flag, counter increments, JSON output |
| `benchmarks/c-luindex/index.c` | Add: posting_entries counter increment |
| `benchmarks/c-luindex/tokenizer.c` | Add: tokens_generated counter increment |
| `benchmarks/c-luindex/LuceneTermDumper.java` | Add: operation counters, JSON stats output |
| `benchmarks/c-luindex/test_luindex_workload.py` | NEW: workload + allocation comparison tests |
| `benchmarks/c-lusearch/lusearch.h` | Add: workload counter globals |
| `benchmarks/c-lusearch/lusearch.c` | Add: `--workload-stats` flag, JSON output |
| `benchmarks/c-lusearch/searcher.c` | Add: documents_scored, results_collected counters |
| `benchmarks/c-lusearch/LuceneSearcher.java` | Add: operation counters, JSON stats output |
| `benchmarks/c-lusearch/test_lusearch_workload.py` | NEW: workload + allocation tests |
| `benchmarks/c-sunflow/sunflow.h` | Add: workload counter globals |
| `benchmarks/c-sunflow/sunflow.c` | Add: `--workload-stats` flag, JSON output |
| `benchmarks/c-sunflow/render.c` | Add: ray counters (primary, shadow, reflection, refraction) |
| `benchmarks/c-sunflow/bvh.c` | Add: bvh_nodes_traversed, ray_triangle_tests, ray_sphere_tests counters |
| `benchmarks/c-sunflow/JavaSunflow.java` | NEW: Java reference ray tracer (~500 lines) |
| `benchmarks/c-sunflow/test_sunflow_equivalence.py` | Modify: switch golden from C to Java |
| `benchmarks/c-sunflow/test_sunflow_workload.py` | NEW: workload + allocation tests |
| `benchmarks/c-xalan/xalan.h` | Add: workload counter globals |
| `benchmarks/c-xalan/xalan.c` | Add: `--workload-stats` flag, JSON output |
| `benchmarks/c-xalan/xsl_transform.c` | Add: xml_nodes_visited, templates_matched counters |
| `benchmarks/c-xalan/XalanTransformer.java` | Add: operation counters, JSON stats output |
| `benchmarks/c-xalan/test_xalan_workload.py` | NEW: workload + allocation tests |

---

### Task 1: Extend conftest.py with workload comparison helpers

**Files:**
- Modify: `benchmarks/conftest.py`

- [ ] **Step 1: Add JSON stats loading and comparison functions to conftest.py**

Append to the end of `benchmarks/conftest.py`:

```python
# ── Workload stats helpers ────────────────────────────────────────────────────

def load_workload_stats(path):
    """Load a workload_stats.json file. Returns dict."""
    with open(path) as f:
        return json.load(f)


def assert_counter_match(c_stats, java_stats, counter_name, tolerance=0.0, label=""):
    """Assert a single counter matches within tolerance (fractional, e.g. 0.20 = ±20%).
    tolerance=0.0 means exact match."""
    c_val = c_stats["counters"].get(counter_name, 0)
    j_val = java_stats["counters"].get(counter_name, 0)
    if tolerance == 0.0:
        assert c_val == j_val, (
            f"{label}{counter_name}: C={c_val} != Java={j_val}"
        )
    else:
        if j_val == 0:
            assert c_val == 0, f"{label}{counter_name}: Java=0 but C={c_val}"
            return
        ratio = c_val / j_val
        assert (1.0 - tolerance) <= ratio <= (1.0 + tolerance), (
            f"{label}{counter_name}: C={c_val}, Java={j_val}, ratio={ratio:.3f}, "
            f"expected within ±{tolerance*100:.0f}%"
        )


def assert_allocation_nontrivial(stats, min_allocs=1000, min_bytes=100_000):
    """Assert that allocation stats show real work was done."""
    alloc = stats.get("allocation", {})
    total_allocs = alloc.get("total_allocs", 0)
    total_bytes = alloc.get("total_bytes", 0)
    lang = stats.get("language", "?")
    assert total_allocs >= min_allocs, (
        f"{lang}: only {total_allocs} allocs (expected >= {min_allocs})"
    )
    assert total_bytes >= min_bytes, (
        f"{lang}: only {total_bytes} bytes (expected >= {min_bytes})"
    )


def assert_c_leaner_than_java(c_stats, java_stats, max_ratio=0.8):
    """Assert C allocates fewer bytes than Java (expected due to no object headers)."""
    c_bytes = c_stats.get("allocation", {}).get("total_bytes", 0)
    j_bytes = java_stats.get("allocation", {}).get("total_bytes", 0)
    if j_bytes == 0:
        return  # can't compare
    ratio = c_bytes / j_bytes
    assert ratio <= max_ratio, (
        f"C/Java byte ratio {ratio:.3f} > {max_ratio} "
        f"(C={c_bytes}, Java={j_bytes})"
    )


def generate_allocation_report(c_stats, java_stats, advantages):
    """Generate a human-readable allocation comparison report.
    advantages: list of strings describing C's structural advantages."""
    c_alloc = c_stats.get("allocation", {})
    j_alloc = java_stats.get("allocation", {})
    c_bytes = c_alloc.get("total_bytes", 0)
    j_bytes = j_alloc.get("total_bytes", 0)
    c_allocs = c_alloc.get("total_allocs", 0)
    j_allocs = j_alloc.get("total_allocs", 0)
    bench = c_stats.get("benchmark", "unknown")

    byte_ratio = c_bytes / j_bytes if j_bytes > 0 else 0
    alloc_ratio = c_allocs / j_allocs if j_allocs > 0 else 0

    lines = [
        f"=== Allocation Profile Comparison: {bench} ===",
        f"{'':24s} {'C':>14s} {'Java':>14s} {'Ratio':>8s}",
        f"{'Total allocations:':24s} {c_allocs:>14,d} {j_allocs:>14,d} {alloc_ratio:>7.2f}x",
        f"{'Total bytes:':24s} {c_bytes:>14,d} {j_bytes:>14,d} {byte_ratio:>7.2f}x",
    ]

    # Size distribution if available
    c_dist = c_alloc.get("size_distribution", {})
    j_dist = j_alloc.get("size_distribution", {})
    if c_dist:
        lines.append("")
        lines.append("Size distribution (C):")
        for bucket, count in sorted(c_dist.items()):
            pct = count / c_allocs * 100 if c_allocs > 0 else 0
            lines.append(f"  {bucket:>10s}: {count:>12,d} ({pct:5.1f}%)")
    if j_dist:
        lines.append("")
        lines.append("Size distribution (Java):")
        for bucket, count in sorted(j_dist.items()):
            pct = count / j_allocs * 100 if j_allocs > 0 else 0
            lines.append(f"  {bucket:>10s}: {count:>12,d} ({pct:5.1f}%)")

    if advantages:
        lines.append("")
        lines.append("C Structural Advantages:")
        for adv in advantages:
            lines.append(f"  - {adv}")

    # Counter comparison
    c_counters = c_stats.get("counters", {})
    j_counters = java_stats.get("counters", {})
    if c_counters and j_counters:
        lines.append("")
        lines.append("Operation Counters:")
        all_keys = sorted(set(c_counters.keys()) | set(j_counters.keys()))
        for key in all_keys:
            c_v = c_counters.get(key, 0)
            j_v = j_counters.get(key, 0)
            ratio = c_v / j_v if j_v > 0 else 0
            lines.append(f"  {key:30s}: C={c_v:>12,d}  Java={j_v:>12,d}  ratio={ratio:.3f}")

    return lines
```

- [ ] **Step 2: Verify conftest.py still imports cleanly**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
python3 -c "import conftest; print('OK')"
```
Expected: `OK`

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/conftest.py
git commit -m "feat: add workload stats helpers to conftest.py"
```

---

### Task 2: Add workload stats to C luindex

**Files:**
- Modify: `benchmarks/c-luindex/luindex.h`
- Modify: `benchmarks/c-luindex/luindex.c`
- Modify: `benchmarks/c-luindex/tokenizer.c`
- Modify: `benchmarks/c-luindex/index.c`

- [ ] **Step 1: Add counter globals to luindex.h**

Add after the existing `extern long alloc_by_bucket[];` line in `luindex.h`:

```c
/* Workload counters */
extern long wl_tokens_generated;
extern long wl_posting_entries;
extern long wl_input_bytes_read;
```

- [ ] **Step 2: Define counter globals in alloc_track.c**

Add to `benchmarks/c-luindex/alloc_track.c`:

```c
long wl_tokens_generated = 0;
long wl_posting_entries = 0;
long wl_input_bytes_read = 0;
```

- [ ] **Step 3: Increment token counter in tokenizer.c**

In `tokenizer.c`, in the `tokenize()` function, after each token is added to the list (the line `tl->tokens[tl->count++] = token;`), add:

```c
wl_tokens_generated++;
```

- [ ] **Step 4: Increment posting entry counter in index.c**

In `index.c`, in `index_add_document()`, after `posting_list_add(pl, doc_id, 1)`, add:

```c
wl_posting_entries++;
```

- [ ] **Step 5: Add --workload-stats flag and JSON output to luindex.c**

Add CLI parsing for `--workload-stats <path>` alongside the existing `--alloc-stats`. After the summary output in `main()`, add JSON writing:

```c
static void write_workload_json(const char *path, int docs, int terms, long input_bytes)
{
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "ERROR: cannot write %s\n", path); return; }
    fprintf(f, "{\n");
    fprintf(f, "  \"benchmark\": \"luindex\",\n");
    fprintf(f, "  \"language\": \"c\",\n");
    fprintf(f, "  \"counters\": {\n");
    fprintf(f, "    \"documents_parsed\": %d,\n", docs);
    fprintf(f, "    \"tokens_generated\": %ld,\n", wl_tokens_generated);
    fprintf(f, "    \"unique_terms\": %d,\n", terms);
    fprintf(f, "    \"posting_entries\": %ld,\n", wl_posting_entries);
    fprintf(f, "    \"input_bytes_read\": %ld\n", input_bytes);
    fprintf(f, "  },\n");
    fprintf(f, "  \"allocation\": {\n");
    fprintf(f, "    \"total_allocs\": %ld,\n", alloc_count);
    fprintf(f, "    \"total_bytes\": %ld,\n", alloc_bytes);
    fprintf(f, "    \"total_frees\": %ld,\n", free_count);
    fprintf(f, "    \"size_distribution\": {\n");
    fprintf(f, "      \"0-16\": %ld,\n", alloc_by_bucket[0]);
    fprintf(f, "      \"17-64\": %ld,\n", alloc_by_bucket[1] + alloc_by_bucket[2]);
    fprintf(f, "      \"65-256\": %ld,\n", alloc_by_bucket[3] + alloc_by_bucket[4]);
    fprintf(f, "      \"257+\": %ld\n", alloc_by_bucket[5] + alloc_by_bucket[6] + alloc_by_bucket[7]);
    fprintf(f, "    }\n");
    fprintf(f, "  }\n");
    fprintf(f, "}\n");
    fclose(f);
}
```

In `main()`, add `--workload-stats` parsing alongside existing flags, track `input_bytes` by summing `ftell()` after reading each file, and call `write_workload_json()` at the end. Also enable `track_allocs = 1` when `--workload-stats` is given.

- [ ] **Step 6: Build and test**

```bash
cd benchmarks/c-luindex
make clean && make
./luindex -s small --workload-stats /tmp/test_luindex_stats.json
cat /tmp/test_luindex_stats.json
```

Expected: JSON with all counters populated, documents_parsed=500.

- [ ] **Step 7: Commit**

```bash
git add -f benchmarks/c-luindex/luindex.h benchmarks/c-luindex/luindex.c benchmarks/c-luindex/tokenizer.c benchmarks/c-luindex/index.c benchmarks/c-luindex/alloc_track.c
git commit -m "feat: add workload stats JSON output to c-luindex"
```

---

### Task 3: Add workload stats to LuceneTermDumper.java

**Files:**
- Modify: `benchmarks/c-luindex/LuceneTermDumper.java`

- [ ] **Step 1: Add counters and JSON output**

Add counter fields at the top of `main()`, increment them during indexing and term enumeration, and add a JSON output path as an optional 3rd CLI argument. After all work is done, write `workload_stats.json`:

Key counters to track:
- `documentsIndexed` — increment in the document loop
- `tokensGenerated` — read from Lucene's `terms.getSumTotalTermFreq()` after indexing
- `uniqueTerms` — count from terms enumeration (already tracked as `totalTerms`)
- `postingEntries` — sum `docFreq` across all terms
- `inputBytesRead` — track bytes from `line.length()` in the reader loop

For allocation estimation:
- `totalAllocs` — count key `new` operations: `new Document()`, `new Field()`, `new FieldType()`, etc.
- `totalBytes` — estimate: each Document ~200B, each Field ~120B, FieldType ~80B (16B header + fields)

Write JSON using `fprintf`-style string building (no org.json dependency):

```java
// After cleanup, write stats if path provided
if (args.length > 2) {
    String statsPath = args[2];
    try (PrintWriter sw = new PrintWriter(new FileWriter(statsPath))) {
        sw.println("{");
        sw.println("  \"benchmark\": \"luindex\",");
        sw.println("  \"language\": \"java\",");
        sw.println("  \"counters\": {");
        sw.printf("    \"documents_parsed\": %d,%n", docCount);
        sw.printf("    \"tokens_generated\": %d,%n", tokensGenerated);
        sw.printf("    \"unique_terms\": %d,%n", totalTerms);
        sw.printf("    \"posting_entries\": %d,%n", postingEntries);
        sw.printf("    \"input_bytes_read\": %d%n", inputBytesRead);
        sw.println("  },");
        sw.println("  \"allocation\": {");
        sw.printf("    \"total_allocs\": %d,%n", totalAllocs);
        sw.printf("    \"total_bytes\": %d,%n", totalBytes);
        sw.printf("    \"total_frees\": 0%n");
        sw.println("  }");
        sw.println("}");
    }
}
```

- [ ] **Step 2: Recompile and test**

```bash
cd benchmarks/c-luindex
javac -cp "lib/*" LuceneTermDumper.java
java -cp ".:lib/*" LuceneTermDumper \
    ../dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md \
    /tmp/java_terms.tsv \
    /tmp/test_java_luindex_stats.json
cat /tmp/test_java_luindex_stats.json
```

Expected: JSON with counters, documents_parsed=500.

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-luindex/LuceneTermDumper.java
git commit -m "feat: add workload stats to LuceneTermDumper.java"
```

---

### Task 4: Create test_luindex_workload.py

**Files:**
- Create: `benchmarks/c-luindex/test_luindex_workload.py`

- [ ] **Step 1: Write the workload test suite**

```python
# benchmarks/c-luindex/test_luindex_workload.py
"""Workload equivalence tests: C luindex vs Java Lucene operation counts and allocation profiles."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java, load_workload_stats, sha256_file, write_metadata,
    assert_counter_match, assert_allocation_nontrivial, assert_c_leaner_than_java,
    generate_allocation_report, save_test_output, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
LUINDEX_BIN = BENCHMARK_DIR / "luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

C_ADVANTAGES = [
    "No 16-byte object header per allocation",
    "char* strings vs Java String (object header + char[] backing = 2 allocs per string)",
    "Hash entries ~24 bytes (C) vs ~48 bytes (Java HashMap.Node)",
    "Posting arrays use realloc (in-place) vs Java ArrayList copy-on-resize",
    "No iterator/wrapper objects for collection traversal",
]


def _ensure_input():
    if not INPUT_FILE.exists():
        pytest.skip(f"Input not found: {INPUT_FILE}")


def _ensure_c_binary():
    if not LUINDEX_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not LUINDEX_BIN.exists():
        pytest.skip("C luindex binary not found")


def _ensure_lucene_lib():
    if not LUCENE_LIB.exists() or not list(LUCENE_LIB.glob("*.jar")):
        LUCENE_LIB.mkdir(parents=True, exist_ok=True)
        for jar in DACAPO_LUCENE_JARS.glob("lucene-core-*.jar"):
            (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())
        for jar in DACAPO_LUCENE_JARS.glob("lucene-backward-codecs-*.jar"):
            (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())


def _generate_java_stats():
    _ensure_input()
    _ensure_lucene_lib()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "LuceneTermDumper.java"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    run_java(cp, "LuceneTermDumper", [
        str(INPUT_FILE),
        str(GOLDEN_DIR / "terms.tsv"),
        str(GOLDEN_DIR / "workload_stats.json"),
    ])


def _run_c_stats(tmp_path):
    _ensure_c_binary()
    _ensure_input()
    stats_path = tmp_path / "workload_stats.json"
    subprocess.run(
        [str(LUINDEX_BIN), "--linedoc", str(INPUT_FILE),
         "--workload-stats", str(stats_path),
         "--output", str(tmp_path / "index")],
        check=True, capture_output=True, cwd=str(BENCHMARK_DIR),
    )
    return stats_path


@pytest.fixture(scope="module")
def java_stats(regenerate):
    if regenerate:
        _generate_java_stats()
    stats_path = GOLDEN_DIR / "workload_stats.json"
    if not stats_path.exists():
        pytest.skip("Java stats not found. Run with --regenerate")
    return load_workload_stats(stats_path)


@pytest.fixture(scope="module")
def c_stats(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_luindex_workload")
    return load_workload_stats(_run_c_stats(tmp))


@pytest.fixture(scope="module", autouse=True)
def save_report(c_stats, java_stats, save_outputs):
    yield
    if not save_outputs:
        return
    report = generate_allocation_report(c_stats, java_stats, C_ADVANTAGES)
    save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)


# ── Workload tests ────────────────────────────────────────────────────────────

def test_workload_documents_parsed(c_stats, java_stats):
    """Both process the same number of documents."""
    assert_counter_match(c_stats, java_stats, "documents_parsed", tolerance=0.0)


def test_workload_input_bytes(c_stats, java_stats):
    """Both read the same input bytes."""
    assert_counter_match(c_stats, java_stats, "input_bytes_read", tolerance=0.0)


def test_workload_tokens(c_stats, java_stats):
    """Token counts within 20% (tokenizer differences expected)."""
    assert_counter_match(c_stats, java_stats, "tokens_generated", tolerance=0.20)


def test_workload_posting_entries(c_stats, java_stats):
    """Posting entry counts within 15%."""
    assert_counter_match(c_stats, java_stats, "posting_entries", tolerance=0.15)


# ── Allocation tests ─────────────────────────────────────────────────────────

def test_allocation_nontrivial_c(c_stats):
    """C performs substantial allocation work."""
    assert_allocation_nontrivial(c_stats)


def test_allocation_nontrivial_java(java_stats):
    """Java performs substantial allocation work."""
    assert_allocation_nontrivial(java_stats)


def test_allocation_c_leaner(c_stats, java_stats):
    """C allocates fewer bytes than Java (no object headers, etc.)."""
    assert_c_leaner_than_java(c_stats, java_stats, max_ratio=0.8)


def test_allocation_report_generated(save_outputs):
    """Workload report saved for thesis use."""
    if not save_outputs:
        pytest.skip("Output saving disabled")
    report_path = BENCHMARK_DIR / "test_outputs" / "workload_report.txt"
    assert report_path.exists(), "workload_report.txt not generated"
```

- [ ] **Step 2: Run the test suite**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-luindex/test_luindex_workload.py --regenerate -v
```

Expected: All 8 tests pass.

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-luindex/test_luindex_workload.py
git commit -m "feat: add c-luindex workload equivalence tests"
```

---

### Task 5: Add workload stats to C lusearch

**Files:**
- Modify: `benchmarks/c-lusearch/lusearch.h`
- Modify: `benchmarks/c-lusearch/lusearch.c`
- Modify: `benchmarks/c-lusearch/searcher.c`
- Modify: `benchmarks/c-lusearch/alloc_track.c`

- [ ] **Step 1: Add counter globals to lusearch.h**

```c
/* Workload counters */
extern long wl_documents_scored;
extern long wl_results_collected;
```

- [ ] **Step 2: Define globals in alloc_track.c, increment in searcher.c**

In `searcher.c`, in `search_term()`:
- Increment `wl_documents_scored` for each posting evaluated (inside the `for` loop over `entry->doc_count`)
- Increment `wl_results_collected` for each `collector_add()` call that succeeds

- [ ] **Step 3: Add --workload-stats flag and JSON output to lusearch.c**

Same pattern as luindex: parse `--workload-stats <path>`, enable `track_allocs`, write JSON at end with counters:
- `queries_executed` — from `total_queries` (already computed)
- `terms_looked_up` — same as queries_executed (1 lookup per query)
- `documents_scored` — from `wl_documents_scored`
- `results_collected` — from `wl_results_collected`

Plus the allocation block (same pattern as luindex).

- [ ] **Step 4: Build and test**

```bash
cd benchmarks/c-lusearch
make clean && make
./lusearch -s small -t 1 --workload-stats /tmp/test_lusearch_stats.json
cat /tmp/test_lusearch_stats.json
```

Expected: JSON with queries_executed=2048 (8 query sets × 256 terms).

- [ ] **Step 5: Commit**

```bash
git add -f benchmarks/c-lusearch/lusearch.h benchmarks/c-lusearch/lusearch.c benchmarks/c-lusearch/searcher.c benchmarks/c-lusearch/alloc_track.c
git commit -m "feat: add workload stats JSON output to c-lusearch"
```

---

### Task 6: Add workload stats to LuceneSearcher.java

**Files:**
- Modify: `benchmarks/c-lusearch/LuceneSearcher.java`

- [ ] **Step 1: Add counters and JSON output**

Same pattern as LuceneTermDumper: add counter fields, increment during search, accept optional stats path as 6th CLI arg.

Counters:
- `queriesExecuted` — increment per query term
- `termsLookedUp` — same as queriesExecuted
- `documentsScored` — sum of `topDocs.totalHits.value` across queries
- `resultsCollected` — sum of `topDocs.scoreDocs.length` across queries

Allocation estimation:
- `totalAllocs` — count TermQuery, TopDocs, ScoreDoc objects
- `totalBytes` — estimate: TermQuery ~80B, TopDocs ~100B, ScoreDoc ~40B each

Write JSON with same format.

- [ ] **Step 2: Recompile and test**

```bash
cd benchmarks/c-lusearch
javac -cp "lib/*" LuceneSearcher.java
java -cp ".:lib/*" LuceneSearcher \
    ../dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md \
    data/queries 10 /tmp/java_search.tsv 10 \
    /tmp/test_java_lusearch_stats.json
cat /tmp/test_java_lusearch_stats.json
```

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-lusearch/LuceneSearcher.java
git commit -m "feat: add workload stats to LuceneSearcher.java"
```

---

### Task 7: Create test_lusearch_workload.py

**Files:**
- Create: `benchmarks/c-lusearch/test_lusearch_workload.py`

- [ ] **Step 1: Write the workload test suite**

Same structure as test_luindex_workload.py. Key differences:

Counter tests:
- `test_workload_queries_executed` — exact match
- `test_workload_terms_looked_up` — exact match
- `test_workload_documents_scored` — within 30% (different indexes)
- `test_workload_results_collected` — within 30%

Allocation tests: same 4 tests as luindex.

C advantages:
```python
C_ADVANTAGES = [
    "No 16-byte object header per allocation",
    "Stack-allocated ScoredDoc arrays vs Java heap-allocated ScoreDoc objects",
    "Direct binary search on sorted array vs Java TreeMap abstraction",
    "Per-query collector reuse vs Java fresh allocation per query",
    "No TermQuery/TopDocs wrapper objects",
]
```

- [ ] **Step 2: Run and verify**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-lusearch/test_lusearch_workload.py --regenerate -v
```

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-lusearch/test_lusearch_workload.py
git commit -m "feat: add c-lusearch workload equivalence tests"
```

---

### Task 8: Add workload stats to C sunflow

**Files:**
- Modify: `benchmarks/c-sunflow/sunflow.h`
- Modify: `benchmarks/c-sunflow/sunflow.c`
- Modify: `benchmarks/c-sunflow/render.c`
- Modify: `benchmarks/c-sunflow/bvh.c`
- Modify: `benchmarks/c-sunflow/alloc_track.c`

- [ ] **Step 1: Add counter globals to sunflow.h**

```c
/* Workload counters */
extern long wl_rays_cast;
extern long wl_ray_triangle_tests;
extern long wl_ray_sphere_tests;
extern long wl_pixels_shaded;
extern long wl_bvh_nodes_traversed;
```

- [ ] **Step 2: Define globals in alloc_track.c**

- [ ] **Step 3: Increment counters in render.c**

In `trace_ray()`:
- `wl_rays_cast++` at entry
- `wl_pixels_shaded++` at end of `render_tile()` when color is non-black

In shadow ray loop: `wl_rays_cast++` per shadow sample.

- [ ] **Step 4: Increment counters in bvh.c**

In `bvh_intersect()`:
- `wl_bvh_nodes_traversed++` at each stack pop
- `wl_ray_triangle_tests++` at each `ray_triangle()` call
- `wl_ray_sphere_tests++` at each `ray_sphere()` call

- [ ] **Step 5: Add --workload-stats and JSON output to sunflow.c**

Same pattern. Counters:
- `rays_cast`, `ray_triangle_tests`, `ray_sphere_tests`, `pixels_shaded`, `bvh_nodes_traversed`

- [ ] **Step 6: Build and test**

```bash
cd benchmarks/c-sunflow
make clean && make
./sunflow -s small --workload-stats /tmp/test_sunflow_stats.json
cat /tmp/test_sunflow_stats.json
```

- [ ] **Step 7: Commit**

```bash
git add -f benchmarks/c-sunflow/sunflow.h benchmarks/c-sunflow/sunflow.c benchmarks/c-sunflow/render.c benchmarks/c-sunflow/bvh.c benchmarks/c-sunflow/alloc_track.c
git commit -m "feat: add workload stats JSON output to c-sunflow"
```

---

### Task 9: Create JavaSunflow.java

**Files:**
- Create: `benchmarks/c-sunflow/JavaSunflow.java`

This is the largest task. The Java ray tracer must match C's scene, algorithm, and output format.

- [ ] **Step 1: Write JavaSunflow.java**

The file should contain:
1. **Vec3 class** — immutable 3D vector (add, sub, mul, dot, cross, normalize, length)
2. **Ray class** — origin, direction, tmin, tmax
3. **Triangle class** — v0, v1, v2, normal, material index
4. **Sphere class** — center, radius, material index
5. **Material class** — diffuse color, specular, reflectivity, transparency, ior
6. **AABB class** — min, max corners
7. **BVHNode class** — bbox, left, right, triStart, triCount
8. **HitRecord class** — t, hit flag, normal, material index, point
9. **Scene class** — triangles, spheres, materials, BVH nodes, light, camera
10. **Scene builder** — `createCornellBox()` matching C's `scene_create_cornell_box()`
11. **BVH builder** — recursive midpoint split, same leaf threshold (4)
12. **Ray-triangle intersection** — Möller-Trumbore (matching C's `ray_triangle()`)
13. **Ray-sphere intersection** — analytic (matching C's `ray_sphere()`)
14. **Ray-AABB intersection** — slab test (matching C's `ray_aabb()`)
15. **BVH traversal** — stack-based (matching C's `bvh_intersect()`)
16. **Whitted tracer** — `traceRay()` with diffuse, specular, shadow, reflection, refraction
17. **Rendering loop** — per-pixel ray generation, camera setup matching C
18. **PPM output** — P6 binary format
19. **JSON stats output** — workload_stats.json with all counters
20. **Counter tracking** — rays_cast, ray_triangle_tests, ray_sphere_tests, pixels_shaded, bvh_nodes_traversed, plus allocation estimates

The scene must match C exactly:
- Camera: origin (2.5, 2.5, 9.5), target (2.5, 2.0, 2.5), FOV 45°, up (0,1,0)
- Cornell box walls: 5 quads (each = 2 triangles), colors red/green/white
- 2 Utah teapots at specific positions (read teapot data from C's `scene.c`)
- 2 glass spheres
- Area light: position, emission, size matching C
- Materials: same diffuse/specular/reflectivity/transparency/IOR values
- Shadow samples: 4 (C default)
- Max depth: 5 (C default)

**Key difference to document**: In Java, every Vec3, Ray, HitRecord is a `new` heap allocation. In C, these are stack variables. This is the dominant allocation difference.

Allocation tracking:
- Count every `new Vec3()`, `new Ray()`, `new HitRecord()` as an allocation
- Estimate sizes: Vec3=40B (16B header + 3×8B double), Ray=72B, HitRecord=80B

- [ ] **Step 2: Compile and test**

```bash
cd benchmarks/c-sunflow
javac JavaSunflow.java
java JavaSunflow 32 32 /tmp/java_render.ppm /tmp/java_sunflow_stats.json
# View the image
sips -s format png /tmp/java_render.ppm --out /tmp/java_render.png
open /tmp/java_render.png
```

Expected: Cornell box image matching C's output (within floating-point tolerance).

- [ ] **Step 3: Compare C and Java renders visually**

```bash
./sunflow -s small --output /tmp/c_render.ppm
# Compare side by side
sips -s format png /tmp/c_render.ppm --out /tmp/c_render.png
open /tmp/c_render.png /tmp/java_render.png
```

Both should show the same Cornell box scene.

- [ ] **Step 4: Commit**

```bash
git add -f benchmarks/c-sunflow/JavaSunflow.java
git commit -m "feat: add JavaSunflow.java reference ray tracer"
```

---

### Task 10: Update test_sunflow_equivalence.py — switch to Java golden

**Files:**
- Modify: `benchmarks/c-sunflow/test_sunflow_equivalence.py`

- [ ] **Step 1: Update golden generation to use Java**

Change `_generate_golden()` to compile and run `JavaSunflow.java` instead of the C binary. The golden PPM now comes from Java.

Update `_generate_golden()`:
```python
def _generate_golden():
    """Run Java sunflow to produce golden reference."""
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    golden_ppm = GOLDEN_DIR / f"render_{RESOLUTION}x{RESOLUTION}.ppm"
    src = BENCHMARK_DIR / "JavaSunflow.java"
    compile_java(src, outdir=BENCHMARK_DIR)
    run_java(str(BENCHMARK_DIR), "JavaSunflow", [
        str(RESOLUTION), str(RESOLUTION),
        str(golden_ppm),
    ])
    write_metadata(GOLDEN_DIR, {"source": "JavaSunflow", "resolution": RESOLUTION})
```

- [ ] **Step 2: Relax thresholds for C-vs-Java comparison**

```python
PIXEL_AGREEMENT_MIN = 0.85  # was 0.95 (C-vs-C)
PSNR_MIN = 25.0             # was 30.0
```

- [ ] **Step 3: Run tests with --regenerate**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-sunflow/test_sunflow_equivalence.py --regenerate -v
```

Expected: All tests pass (determinism test compares C vs C, pixel/PSNR compare C vs Java golden).

- [ ] **Step 4: Commit**

```bash
git add -f benchmarks/c-sunflow/test_sunflow_equivalence.py
git commit -m "feat: upgrade sunflow equivalence to use Java golden reference"
```

---

### Task 11: Create test_sunflow_workload.py

**Files:**
- Create: `benchmarks/c-sunflow/test_sunflow_workload.py`

- [ ] **Step 1: Write the workload test suite**

Counter tests:
- `test_workload_rays_cast` — within 5% (same scene geometry)
- `test_workload_ray_triangle_tests` — within 10% (BVH differences)
- `test_workload_ray_sphere_tests` — exact match (same sphere count)
- `test_workload_pixels_shaded` — exact match (same resolution)
- `test_workload_bvh_nodes_traversed` — within 20%

Allocation tests — same 4 tests, but with wider ratio:
```python
# C sunflow has minimal heap allocation (Vec3/Ray on stack)
# Java sunflow heap-allocates every Vec3/Ray
# C/Java byte ratio may be as low as 0.01x
assert_c_leaner_than_java(c_stats, java_stats, max_ratio=0.5)
```

C advantages:
```python
C_ADVANTAGES = [
    "Vec3 and Ray are stack-allocated (zero heap allocs vs millions in Java)",
    "BVH nodes in flat array vs Java linked objects",
    "Framebuffer: single malloc(w*h*3) vs Java BufferedImage with multiple arrays",
    "No object headers on any math types",
    "HitRecord on stack vs heap-allocated in Java",
]
```

Java stats generation: compile and run `JavaSunflow.java` with stats output path.

- [ ] **Step 2: Run and verify**

```bash
pytest c-sunflow/test_sunflow_workload.py --regenerate -v
```

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-sunflow/test_sunflow_workload.py
git commit -m "feat: add c-sunflow workload equivalence tests"
```

---

### Task 12: Add workload stats to C xalan

**Files:**
- Modify: `benchmarks/c-xalan/xalan.h`
- Modify: `benchmarks/c-xalan/xalan.c`
- Modify: `benchmarks/c-xalan/xsl_transform.c`
- Modify: `benchmarks/c-xalan/alloc_track.c`

- [ ] **Step 1: Add counter globals to xalan.h**

```c
/* Workload counters */
extern long wl_xml_nodes_visited;
extern long wl_templates_matched;
extern long wl_output_chars_written;
```

- [ ] **Step 2: Define globals, increment in xsl_transform.c**

- `wl_templates_matched++` in `find_template()` when a match is found
- `wl_xml_nodes_visited++` in `apply_templates()` for each child node visited
- `wl_output_chars_written` — set from `strlen(xml_serialize(result))` in the worker

- [ ] **Step 3: Add --workload-stats and JSON output to xalan.c**

Counters:
- `transforms_executed` — from existing transform count
- `xml_nodes_visited` — from `wl_xml_nodes_visited`
- `templates_matched` — from `wl_templates_matched`
- `output_chars_written` — from `wl_output_chars_written`

- [ ] **Step 4: Build and test**

```bash
cd benchmarks/c-xalan
make clean && make
./xalan -s small --workload-stats /tmp/test_xalan_stats.json
cat /tmp/test_xalan_stats.json
```

- [ ] **Step 5: Commit**

```bash
git add -f benchmarks/c-xalan/xalan.h benchmarks/c-xalan/xalan.c benchmarks/c-xalan/xsl_transform.c benchmarks/c-xalan/alloc_track.c
git commit -m "feat: add workload stats JSON output to c-xalan"
```

---

### Task 13: Add workload stats to XalanTransformer.java

**Files:**
- Modify: `benchmarks/c-xalan/XalanTransformer.java`

- [ ] **Step 1: Add counters and JSON output**

Counters:
- `transformsExecuted` — increment per successful `transformer.transform()` call
- `xmlNodesVisited` — parse each XML file to count elements before transform: walk DOM tree
- `templatesMatched` — not directly available from javax.xml.transform; estimate from stylesheet template count × file count
- `outputCharsWritten` — read output HTML file sizes after transform

For allocation estimation:
- `totalAllocs` — StreamSource + StreamResult + DOM nodes per file
- `totalBytes` — estimate from file sizes and DOM overhead

Accept optional stats path as 3rd CLI arg, write JSON.

- [ ] **Step 2: Recompile and test**

```bash
cd benchmarks/c-xalan
javac XalanTransformer.java
java -cp . XalanTransformer data /tmp/xalan_out /tmp/test_java_xalan_stats.json
cat /tmp/test_java_xalan_stats.json
```

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-xalan/XalanTransformer.java
git commit -m "feat: add workload stats to XalanTransformer.java"
```

---

### Task 14: Create test_xalan_workload.py

**Files:**
- Create: `benchmarks/c-xalan/test_xalan_workload.py`

- [ ] **Step 1: Write the workload test suite**

Counter tests:
- `test_workload_transforms_executed` — exact match
- `test_workload_xml_nodes_visited` — within 30%
- `test_workload_templates_matched` — within 40%
- `test_workload_output_chars_written` — within 50%

Allocation tests: same 4.

C advantages:
```python
C_ADVANTAGES = [
    "No 16-byte object header per allocation",
    "DOM nodes: flat structs with child pointers vs Java deep Node hierarchy",
    "String buffers: realloc-grown char* vs Java StringBuilder copy-on-grow",
    "Template matching: function dispatch vs Java polymorphic Transformer",
    "No Source/Result wrapper objects per transform",
]
```

- [ ] **Step 2: Run and verify**

```bash
pytest c-xalan/test_xalan_workload.py --regenerate -v
```

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-xalan/test_xalan_workload.py
git commit -m "feat: add c-xalan workload equivalence tests"
```

---

### Task 15: Integration test — run all workload suites

- [ ] **Step 1: Run all workload tests together**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-*/test_*_workload.py --regenerate -v
```

Expected: All ~32 tests pass (8 per benchmark × 4 benchmarks).

- [ ] **Step 2: Run all tests (equivalence + workload)**

```bash
pytest c-*/test_*_equivalence.py c-*/test_*_workload.py -v
```

Expected: All ~56 tests pass (24 equivalence + 32 workload).

- [ ] **Step 3: Check all workload reports**

```bash
for d in c-luindex c-lusearch c-sunflow c-xalan; do
    echo "=== $d ==="
    cat $d/test_outputs/workload_report.txt
    echo
done
```

Expected: All 4 reports show operation counter comparison and C structural advantages.

- [ ] **Step 4: Verify skip behavior without golden files**

```bash
rm -rf c-*/golden
pytest c-*/test_*_workload.py -v 2>&1 | grep -c SKIPPED
```

Expected: All workload tests SKIPPED.

- [ ] **Step 5: Regenerate and final pass**

```bash
pytest c-*/test_*_equivalence.py c-*/test_*_workload.py --regenerate -v
```

Expected: All tests pass.

- [ ] **Step 6: Commit**

```bash
git commit --allow-empty -m "chore: verify all workload equivalence tests pass"
```
