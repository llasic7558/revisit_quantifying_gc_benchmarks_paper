# cpp-lusearch Phase 0 — Research & Scaffolding Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Stand up the `cpp-lusearch/` directory skeleton and produce an **empirical, default-size-based** scope for Phases 1–7: exactly which Lucene classes load, which methods get hot, and how aggressively to stub cold paths. Default size is the primary correctness target; small is a sanity check; large is deferred.

**Architecture:** Two tracks in one Phase 0 pass.

- **Scaffolding track** (Tasks 1–4, 9–10): skeleton CMake, stub `main.cpp`, `benchmarks.yaml` entry, the binary-format spec Phase 2 implements against, and the skipped-equivalence-test framework Phase 7 unskips.
- **Empirical-scope track** (Tasks 5–8): run DaCapo lusearch at `-s default` under JFR twice — once for class-load events, once for method-sampling — and consolidate the results into `REACHABLE_SET.md` (the authoritative scope list) and `PORT_POLICY.md` (hot-path full / cold-path stub, with a concrete hit threshold).

The two tracks are independent and can be interleaved. Later phases reference `REACHABLE_SET.md` for what to port and `PORT_POLICY.md` for how aggressively to stub.

**Tech Stack:** C++17, CMake 3.16+, ctest, pytest, YAML. Java 11+ with JFR (ships with the JDK). Compilers: GCC on Linux, Clang on macOS. Existing `cpp-common/` libraries.

**Reference files to keep open during execution:**
- `docs/superpowers/specs/2026-04-23-cpp-lusearch-design.md` — the design brief this plan implements
- `cpp-biojava/a1/CMakeLists.txt` and `cpp-biojava/a1/main.cpp` — skeleton pattern to mirror
- `cpp-common/bench_driver.hpp` — the argv parser the stub uses
- `c-lusearch/index_reader.c` — source of the binary format spec
- `c-lusearch/test_lusearch_equivalence.py` — source to adapt
- `perf_harness/benchmarks.yaml` — schema already used by `lusearch` and `biojava-cpp-a1`
- `CMakeLists.txt` (top-level, line 45–50) — add `cpp-lusearch` to the guarded `foreach(_bench …)`

---

## File structure after this plan

**Created:**
- `cpp-lusearch/CMakeLists.txt` — one stub target (`lusearch`) + allocator variants
- `cpp-lusearch/main.cpp` — bench::parse_args stub exercising alloc tracking
- `cpp-lusearch/INDEX_FORMAT.md` — spec of c-luindex's `index.bin` + `norms.bin` format
- `cpp-lusearch/REACHABLE_SET.md` — **empirical** class + method list derived from a JFR-traced DaCapo lusearch default run
- `cpp-lusearch/PORT_POLICY.md` — hot-path-full / cold-path-stub policy with concrete threshold
- `cpp-lusearch/test_lusearch_equivalence.py` — adapted from c-lusearch, default-primary, module-level skip
- `cpp-lusearch/scratch/.gitkeep` — preserves scratch/ directory
- `cpp-lusearch/profiling/.gitkeep` — preserves profiling/ for raw JFR outputs
- `cpp-common/lucene/CMakeLists.txt` — empty subdirectory, Phase 1 fills it
- `docs/superpowers/plans/2026-04-23-cpp-lusearch-phase-0.md` — this file

**Modified:**
- `CMakeLists.txt` (top-level) — add `cpp-lusearch` to the `foreach(_bench …)` list
- `cpp-common/CMakeLists.txt` — `add_subdirectory(lucene)` guarded
- `perf_harness/benchmarks.yaml` — append `lusearch-cpp` entry

**Not created in Phase 0 (deferred to later phases):**
- Any Lucene class implementation
- Any unit tests — stub has no testable logic

---

## Task 1: Scaffold `cpp-lusearch/` directory and wire into top-level CMake

**Files:**
- Create: `cpp-lusearch/CMakeLists.txt`
- Create: `cpp-lusearch/scratch/.gitkeep`
- Create: `cpp-lusearch/profiling/.gitkeep`
- Modify: `CMakeLists.txt` (top-level, line 45–50)

- [ ] **Step 1: Create the skeleton CMakeLists.txt**

Create `cpp-lusearch/CMakeLists.txt`:

```cmake
# cpp-lusearch — C++ shared_ptr port of Lucene 9.x search path.
#
# Phase 0: stub only. main.cpp prints a "not yet implemented" message.
# Phases 1–7 fill in the Lucene class graph per the design brief:
#   docs/superpowers/specs/2026-04-23-cpp-lusearch-design.md

set(CPP_LUSEARCH_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

set(LUSEARCH_SRCS main.cpp)

function(lusearch_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
  target_compile_options(${TARGET} PRIVATE ${CPP_LUSEARCH_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

add_executable(lusearch ${LUSEARCH_SRCS})
lusearch_configure(lusearch -O2)

# Allocator variants at -O2 (same pattern as cpp-biojava).
add_allocator_variants(lusearch SRCS ${LUSEARCH_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check m)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET lusearch_${var})
    set_target_properties(lusearch_${var} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(lusearch_${var} PRIVATE ${CPP_LUSEARCH_WARNINGS} -O2)
  endif()
endforeach()
```

- [ ] **Step 2: Create placeholder directories**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
mkdir -p cpp-lusearch/scratch cpp-lusearch/profiling
touch cpp-lusearch/scratch/.gitkeep cpp-lusearch/profiling/.gitkeep
```

`profiling/` holds the raw `.jfr` recordings from Tasks 5 and 6 for reproducibility. `scratch/` holds runtime output.

- [ ] **Step 3: Wire `cpp-lusearch` into the top-level `CMakeLists.txt`**

Edit top-level `CMakeLists.txt`. Current line 45–46:

```cmake
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava)
```

Change to:

```cmake
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava
               cpp-lusearch)
```

`cpp-lusearch` must appear **after** `cpp-common` so the shared library targets exist first.

- [ ] **Step 4: Verify CMake still configures cleanly**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -5
```

Expected: `-- Generating done` with no new warnings related to `cpp-lusearch`. The build step will fail later because `main.cpp` doesn't exist yet — that's Task 2.

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/CMakeLists.txt cpp-lusearch/scratch/.gitkeep \
        cpp-lusearch/profiling/.gitkeep CMakeLists.txt
git commit -m "cpp-lusearch: scaffold skeleton subdir + top-level CMake wiring"
```

---

## Task 2: Add `main.cpp` stub

**Files:**
- Create: `cpp-lusearch/main.cpp`

- [ ] **Step 1: Write the stub**

Create `cpp-lusearch/main.cpp`:

```cpp
#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include <cstdio>
#include <cstring>
#include <memory>

// Phase 0: stub. Honors -s/--alloc-stats/-n/-t so the harness can register
// the binary; prints a clear not-yet-implemented message to stderr and
// exits 0 so automation doesn't flag a failure. Phases 1–7 replace this
// with a real Lucene search pipeline.

static const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "data/queries";
    if (!std::strcmp(size, "default")) return "data/queries";
    if (!std::strcmp(size, "large"))   return "data/queries";
    return nullptr;
}

int main(int argc, char** argv) {
    bench::Args args;
    int rc = bench::parse_args(argc, argv, args, preset_to_path, "scratch/lusearch.out");
    if (rc != 0) return rc;

    track_allocs = args.alloc_stats ? 1 : 0;

    // Exercise the alloc tracker so --alloc-stats has something to report.
    // Phase 1 replaces this with real Lucene object construction.
    {
        auto smoke = std::make_shared<int>(42);
        (void)smoke;
    }

    std::fprintf(stderr,
        "cpp-lusearch: Phase 0 stub — Lucene port not yet implemented.\n"
        "  input=%s output=%s iterations=%d threads=%d\n",
        args.input, args.output, args.iterations, args.threads);

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

- [ ] **Step 2: Build the stub**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target lusearch 2>&1 | tail -10
```

Expected: `[100%] Built target lusearch` with no warnings.

- [ ] **Step 3: Smoke-test the stub**

```bash
bin=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/lusearch
"$bin" -s default 2>&1
echo "---"
"$bin" -s default --alloc-stats 2>&1
echo "exit: $?"
```

Expected:
- Plain `-s default` prints one "not yet implemented" line, exits 0.
- `--alloc-stats` prints that line plus `alloc_count ≥ 1` + T1/T3 line (Linux) or "T3 unavailable" (macOS).

- [ ] **Step 4: Verify allocator variants build**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target \
    lusearch_mimalloc lusearch_jemalloc lusearch_tcmalloc 2>&1 | tail -10
```

Expected: variants that exist (depend on pkg-config detections) build. Missing variants are silently skipped — fine.

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/main.cpp
git commit -m "cpp-lusearch: Phase 0 main.cpp stub exercising bench_driver + alloc tracking"
```

---

## Task 3: Add `lusearch-cpp` entry to `perf_harness/benchmarks.yaml`

**Files:**
- Modify: `perf_harness/benchmarks.yaml`

- [ ] **Step 1: Append the yaml entry**

Add this entry to `perf_harness/benchmarks.yaml`. Place it **after the existing `biojava` entry** (before the `# ── cpp-biojava pilot` comment block):

```yaml
- name: lusearch-cpp
  tags: [core, cpp-port]
  description: "Lucene BM25 text search — C++ shared_ptr port of Lucene 9.x search path (below-codec simplified)"
  c:
    cwd: cpp-lusearch
    binary: ./lusearch
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 30
      large: 300
  java:
    dacapo_name: lusearch
    cache_warmup:
      - "dacapo-23.11-MR2-chopin.jar"
      - "dacapo-23.11-MR2-chopin/dat/lusearch/*"
    warmup_iterations:
      small: 1
      default: 3
      large: 2
    oracle_csv: "../oracles/lusearch_{size}_liveness.csv"
    heap_sweep: ["64m", "128m", "256m", "512m", "1g"]
    heap_sweep_multipliers: [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    expected_seconds:
      small: 5
      default: 60
      large: 600
```

- [ ] **Step 2: Verify the yaml parses and registers**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
python3 -c "
import yaml
entries = yaml.safe_load(open('perf_harness/benchmarks.yaml'))
names = [e['name'] for e in entries]
assert 'lusearch-cpp' in names, 'lusearch-cpp missing from yaml'
entry = next(e for e in entries if e['name'] == 'lusearch-cpp')
assert entry['c']['cwd'] == 'cpp-lusearch'
assert entry['c']['binary'] == './lusearch'
assert entry['java']['dacapo_name'] == 'lusearch'
print('OK — lusearch-cpp schema valid.')
"
```

Expected: `OK — lusearch-cpp schema valid.`

- [ ] **Step 3: Commit**

```bash
git add perf_harness/benchmarks.yaml
git commit -m "perf_harness: register lusearch-cpp (Phase 0 stub)"
```

---

## Task 4: Document the c-luindex binary index format

**Files:**
- Create: `cpp-lusearch/INDEX_FORMAT.md`

- [ ] **Step 1: Write `INDEX_FORMAT.md`**

Create `cpp-lusearch/INDEX_FORMAT.md`:

````markdown
# c-luindex Binary Index Format

This is the on-disk format that `c-luindex` writes and `c-lusearch` reads. `cpp-lusearch/SimplifiedInvIndex` (Phase 2) implements the reader side in C++.

**Source of truth:** `benchmarks/c-lusearch/index_reader.c` (reader) and `benchmarks/c-luindex/index.c` (writer). If this document disagrees, the C source wins and this document is the bug.

**Byte order:** little-endian (host order on x86_64 / ARM64 Linux and macOS — no explicit byteswap in the C code). The port assumes the same host architecture on reader and writer.

## Files

| File | Contents | Required? |
|---|---|---|
| `index.bin` | Terms + postings | Yes |
| `norms.bin` | Per-document SmallFloat norm | Optional, but needed for BM25 scoring |

## `index.bin` layout

```
+---------------------+
| u32 num_terms       |
+---------------------+
| u32 num_docs        |
+---------------------+
| term[0]             |
+---------------------+
| ...                 |
+---------------------+
| term[num_terms-1]   |
+---------------------+
```

Each `term` record:

```
+-------------------------+
| u16 term_length         |    bytes of the UTF-8 term string
+-------------------------+
| byte[term_length] term  |    NOT null-terminated on disk; reader appends '\0'
+-------------------------+
| u32 doc_count           |    number of postings that follow
+-------------------------+
| posting[0]              |
+-------------------------+
| ...                     |
+-------------------------+
| posting[doc_count-1]    |
+-------------------------+
```

Each `posting` record:

```
+---------------------+
| u32 doc_id          |
+---------------------+
| u32 term_freq       |
+---------------------+
```

### Sort order

Terms are written in **lexicographic byte order** (`memcmp` on the raw UTF-8 bytes). The reader relies on this for O(log n) binary-search lookups. Phase 2's reader must preserve this invariant.

### Derived fields (computed at load time, not stored)

- `sum_total_term_freq` = sum of all `posting.term_freq` across all terms.
- `avg_doc_length` = `(float)((double)sum_total_term_freq / num_docs)`.

## `norms.bin` layout

```
+---------------------+
| u32 num_docs        |    must equal index.bin's num_docs
+---------------------+
| byte[num_docs] norms |
+---------------------+
```

Each byte is a **SmallFloat** encoding of that document's length, matching Lucene's `SmallFloat.intToByte4` quantization. See `c-lusearch/norms.c` for the encoding/decoding functions; Phase 4 transliterates them.

`norms.bin` is optional — if absent, BM25 scoring cannot proceed and the reader must error cleanly. A missing file is not silently zero-filled.

## Reading sequence

1. Open `<dir>/index.bin`.
2. Read `num_terms` (u32), then `num_docs` (u32).
3. For each of `num_terms` iterations:
   a. Read `term_length` (u16).
   b. Read `term_length` bytes of UTF-8.
   c. Read `doc_count` (u32).
   d. Read `doc_count` postings, each `(doc_id u32, term_freq u32)`.
4. Close `index.bin`.
5. Compute `sum_total_term_freq` and `avg_doc_length`.
6. Open `<dir>/norms.bin`. If missing, record `norms=nullptr` and continue — the caller decides whether that's fatal.
7. Read `norms_num_docs` (u32). Must equal `num_docs`; mismatch is a fatal error.
8. Read `num_docs` bytes of norms.
9. Close `norms.bin`.

## Cross-platform concerns

- Writer and reader are the same host architecture in this study (x86_64 Linux measurement host, ARM64 macOS dev host). No byte-swapping path needed.
- All counts are `u32` — indexes larger than `2^32 - 1` terms aren't representable; c-luindex's default input stays well below that limit.
- `fread` error handling: the C reader prints `"ERROR: unexpected end of index file"` on short reads and returns 0. The C++ port should raise / return an error status instead of continuing silently.

## Example: default-size index shape

From `c-luindex -s default` on the DaCapo Wikipedia sample, based on c-luindex's own profiling:
- `num_terms` ≈ 500K–1M
- `num_docs` ≈ 35K (DaCapo luindex default article count)
- `sum_total_term_freq` ≈ 20M–40M

Phase 2 should not hardcode these numbers; they appear here for sanity-checking.
````

- [ ] **Step 2: Cross-reference the spec against `c-lusearch/index_reader.c`**

```bash
grep -n "read_u32\|read_u16\|fread" /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-lusearch/index_reader.c
```

Spot-check that the expected calls appear: `read_u32` for counts/IDs/freqs, `read_u16` for `tlen`, `fread(...,tlen,...)` for term bytes, `fread(norms, 1, num_docs, nf)` for norms.

If the source disagrees with any claim in the spec, update the spec (source is authoritative).

- [ ] **Step 3: Commit**

```bash
git add cpp-lusearch/INDEX_FORMAT.md
git commit -m "cpp-lusearch: document c-luindex binary index format (Phase 2 contract)"
```

---

## Task 5: Capture JFR class-load trace from DaCapo lusearch default

**Files:**
- Create: `cpp-lusearch/profiling/class-load-default.jfr` (raw JFR recording)
- Create: `cpp-lusearch/profiling/class-load-default.txt` (decoded class list)

This task answers the question: **which Lucene classes actually load when DaCapo runs lusearch at default size?** JFR's `jdk.ClassLoad` event captures every class loaded into the JVM; we filter to `org.apache.lucene.*` and `org.dacapo.*` and save the result.

- [ ] **Step 1: Confirm Java + DaCapo jar are present**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
ls -la dacapo-23.11-MR2-chopin.jar
java -version 2>&1
```

Expected: jar exists (~200 MB), Java ≥ 11 present. If Java is missing, escalate — cannot continue.

- [ ] **Step 2: Run DaCapo lusearch at default with JFR class-load recording**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
java \
    -XX:StartFlightRecording=filename=cpp-lusearch/profiling/class-load-default.jfr,\
settings=profile,dumponexit=true,duration=600s \
    -XX:FlightRecorderOptions=stackdepth=0 \
    -jar dacapo-23.11-MR2-chopin.jar lusearch -s default -n 1 2>&1 | tail -20
```

Expected: DaCapo prints its standard banner, runs one iteration of lusearch default (~30–60s), prints `===== DaCapo ... PASSED =====` or similar, and exits 0. The JFR file lands at `cpp-lusearch/profiling/class-load-default.jfr`.

Notes:
- `settings=profile` (not `profile.jfc`) enables the default profile settings which include `jdk.ClassLoad`.
- `stackdepth=0` skips stack trace capture for class-load events (we don't need it; keeps the file small).
- `-n 1` runs exactly one iteration. DaCapo's warmup logic may still run the benchmark 2× (warmup + measured) — that's fine, we want all loaded classes.

If the JVM doesn't recognize `StartFlightRecording` at the command line (older JDKs), fall back to:

```bash
java -XX:+UnlockCommercialFeatures -XX:+FlightRecorder \
     -XX:StartFlightRecording=filename=cpp-lusearch/profiling/class-load-default.jfr,duration=600s,dumponexit=true \
     -jar dacapo-23.11-MR2-chopin.jar lusearch -s default -n 1 2>&1 | tail -20
```

If neither form works, escalate to the controller — JDK version mismatch.

- [ ] **Step 3: Decode the JFR to a plain-text class list**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
jfr print --events jdk.ClassLoad cpp-lusearch/profiling/class-load-default.jfr 2>/dev/null \
  | grep -oE 'loadedClass[^=]*= "[^"]*"' \
  | sed 's/.*= "\(.*\)"/\1/' \
  | sort -u \
  > cpp-lusearch/profiling/class-load-default.txt

wc -l cpp-lusearch/profiling/class-load-default.txt
head -30 cpp-lusearch/profiling/class-load-default.txt
```

Expected: several thousand classes (JVM loads much of the JDK + DaCapo + Lucene + dependencies). The `head` command prints a sorted prefix.

If `jfr print` doesn't produce the `loadedClass = "..."` format on your JDK, fall back:

```bash
jfr print --events jdk.ClassLoad cpp-lusearch/profiling/class-load-default.jfr \
  | awk '/loadedClass/{for(i=1;i<=NF;i++) if($i ~ /^"/) {gsub(/"/,"",$i); print $i}}' \
  | sort -u \
  > cpp-lusearch/profiling/class-load-default.txt
```

- [ ] **Step 4: Extract just the Lucene and DaCapo-lusearch classes**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
grep -E '^org\.apache\.lucene\.|^org\.dacapo\.' cpp-lusearch/profiling/class-load-default.txt \
  > cpp-lusearch/profiling/class-load-lucene.txt
wc -l cpp-lusearch/profiling/class-load-lucene.txt
head -40 cpp-lusearch/profiling/class-load-lucene.txt
```

Expected: ~200–400 Lucene classes loaded (the full codec, analyzer, query, and search surfaces are all pulled in whether or not they're hot).

- [ ] **Step 5: Commit the raw + decoded traces**

The raw `.jfr` file is ~5–20 MB. It's checked in for reproducibility.

```bash
git add cpp-lusearch/profiling/class-load-default.jfr \
        cpp-lusearch/profiling/class-load-default.txt \
        cpp-lusearch/profiling/class-load-lucene.txt
git commit -m "cpp-lusearch: JFR class-load trace for DaCapo lusearch default"
```

---

## Task 6: Capture JFR method-sampling profile from DaCapo lusearch default

**Files:**
- Create: `cpp-lusearch/profiling/method-sample-default.jfr`
- Create: `cpp-lusearch/profiling/method-sample-lucene.txt`

This task answers: **which Lucene methods actually run (and get hot) during default-size lusearch?** JFR's `jdk.ExecutionSample` event captures the top frame at ~20Hz. Summed across a 60-second run, that's ~1200 samples — enough to distinguish hot methods from cold ones. Class-load alone (Task 5) over-estimates scope because the JVM loads many classes that never run.

- [ ] **Step 1: Run DaCapo lusearch default with JFR method profiling**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
java \
    -XX:StartFlightRecording=filename=cpp-lusearch/profiling/method-sample-default.jfr,\
settings=profile,dumponexit=true,duration=600s \
    -jar dacapo-23.11-MR2-chopin.jar lusearch -s default -n 1 2>&1 | tail -20
```

Expected: same run as Task 5 (DaCapo lusearch default, one iteration). JFR file lands at the specified path. Default `profile` settings include `jdk.ExecutionSample` at 20ms intervals.

- [ ] **Step 2: Extract per-method sample counts filtered to Lucene**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
jfr print --events jdk.ExecutionSample cpp-lusearch/profiling/method-sample-default.jfr 2>/dev/null \
  | awk '
    /sampledThread/ { next }
    /stackTrace/    { intrace = 1; next }
    intrace && /name = "[^"]*"/ {
        gsub(/.*name = "/, "")
        gsub(/".*/, "")
        if ($0 ~ /^org\.apache\.lucene\./ || $0 ~ /^org\.dacapo\.harness\./) {
            print $0
        }
        intrace = 0
    }
  ' \
  | sort | uniq -c | sort -rn \
  > cpp-lusearch/profiling/method-sample-lucene.txt

head -40 cpp-lusearch/profiling/method-sample-lucene.txt
wc -l cpp-lusearch/profiling/method-sample-lucene.txt
```

Expected: a ranked list. The top line is the hottest method (highest sample count), typically something like `org.apache.lucene.search.TermQuery.ConstantWeight.scorer` or `BM25Similarity$BM25DocScorer.score`. Lines look like:

```
    142 org.apache.lucene.search.TermScorer.score
    118 org.apache.lucene.search.BooleanScorer.score
     98 org.apache.lucene.search.BM25Similarity$BM25Scorer.score
     ...
      1 org.apache.lucene.util.PriorityQueue.downHeap
```

If the awk parsing produces unexpected output (JDK version variance in `jfr print` formatting), adapt the awk script — the goal is one method name per line with its sample count prefixed. The existing `jfr` CLI doesn't have a built-in "top methods" mode, so parsing is manual.

- [ ] **Step 3: Sanity-check the top-method list**

Eyeball `cpp-lusearch/profiling/method-sample-lucene.txt`:

- Top methods should be in the `org.apache.lucene.search` package (scoring, iteration).
- `org.apache.lucene.index` methods (reading postings) should appear.
- `org.apache.lucene.analysis` should NOT appear (DaCapo lusearch uses pre-tokenized queries — design brief §3.2).
- `org.apache.lucene.codecs` classes may appear here because DaCapo runs the full Lucene codec pipeline. We'll replace that with the L3 SimplifiedInvIndex in cpp-lusearch — noted in `PORT_POLICY.md`.

If `org.apache.lucene.analysis.*` appears in the top 50, that's a surprise — investigate before continuing. DaCapo might analyze queries at runtime; if so, the design brief §3.2 "skip the analyzer layer" assumption is wrong and the Lucene tier scope must expand.

- [ ] **Step 4: Commit the raw + decoded profile**

```bash
git add cpp-lusearch/profiling/method-sample-default.jfr \
        cpp-lusearch/profiling/method-sample-lucene.txt
git commit -m "cpp-lusearch: JFR method-sampling trace for DaCapo lusearch default"
```

---

## Task 7: Consolidate empirical scope into `REACHABLE_SET.md`

**Files:**
- Create: `cpp-lusearch/REACHABLE_SET.md`

This is the authoritative scope document. Future phases read this, not the design brief, when deciding what to port.

- [ ] **Step 1: Enumerate loaded vs hot classes from the traces**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks

# Classes loaded (from Task 5)
loaded=cpp-lusearch/profiling/class-load-lucene.txt

# Classes that have ≥1 sample in the execution profile (from Task 6)
awk '{print $2}' cpp-lusearch/profiling/method-sample-lucene.txt \
  | sed 's/\.[^.]*$//' | sort -u \
  > /tmp/hot-classes.txt

# Loaded-but-not-hot
comm -23 <(sort "$loaded") /tmp/hot-classes.txt > /tmp/loaded-cold.txt
wc -l "$loaded" /tmp/hot-classes.txt /tmp/loaded-cold.txt
```

Expected: `loaded` count (from Task 5) ≥ `hot-classes.txt` count. Roughly: "several hundred loaded, several dozen hot."

- [ ] **Step 2: Write `REACHABLE_SET.md`**

Create `cpp-lusearch/REACHABLE_SET.md`:

````markdown
# cpp-lusearch — Empirical Reachable Set for DaCapo lusearch default

**Source:** JFR `jdk.ClassLoad` + `jdk.ExecutionSample` events from `java -jar dacapo-23.11-MR2-chopin.jar lusearch -s default -n 1` on the measurement host. Raw traces under `cpp-lusearch/profiling/`.

This document is the **authoritative scope** for cpp-lusearch Phases 1–7. The derived-by-inspection list in the design brief §4 is superseded by what this document says.

## Summary

- Classes loaded (whole JVM run): see `profiling/class-load-lucene.txt` — several hundred.
- Classes that had ≥1 execution sample: see derivation below — several dozen.
- Methods with ≥1 sample: see `profiling/method-sample-lucene.txt` — ranked.
- Methods with ≥N samples (hot threshold): see §2 below.

## 1. Hot-class inventory

A class is "hot" if at least one of its methods appears in the execution profile. Generated from the execution samples:

```
(paste the output of /tmp/hot-classes.txt here, e.g. via:
 awk '{print $2}' cpp-lusearch/profiling/method-sample-lucene.txt | sed 's/\.[^.]*$//' | sort -u)
```

**Action for the implementer running this step:** run the awk/sed pipeline and paste the result here as a bullet list. Do not invent the list — it must come from the empirical traces.

## 2. Hot-method inventory

Hot threshold: **≥ 10 samples** at 20ms sampling over a ~30-second run ≈ ≥ 200ms of CPU time. Methods below that are cold and subject to the stub policy in `PORT_POLICY.md`.

From `profiling/method-sample-lucene.txt`:

```
(paste the output of:
 awk '$1 >= 10' cpp-lusearch/profiling/method-sample-lucene.txt
 here as a Markdown code block)
```

**Action for the implementer:** run `awk '$1 >= 10' cpp-lusearch/profiling/method-sample-lucene.txt` and paste the result above. Typical expected output is 15–40 hot methods spanning `TermScorer`, `BooleanScorer`, `BM25Similarity$BM25Scorer`, `PostingsEnum.nextDoc`, `IndexSearcher.search`, `TopScoreDocCollector.collect`, etc.

## 3. Scope decisions triggered by the empirical data

Answer each question based on what the traces show, and commit those answers here:

- **Does the analyzer layer run?** Check if any `org.apache.lucene.analysis.*` method has ≥1 sample.
  - If yes, the design brief §3.2 assumption ("skip analyzer") is wrong. Scope must expand.
  - If no (expected), the assumption holds.

- **Does the codec layer dominate?** Sum samples for `org.apache.lucene.codecs.*`.
  - If > 30% of total Lucene samples, the L3 boundary (SimplifiedInvIndex in place of codec) significantly diverges from Java behavior. Still keep L3 per methodology, but note it loudly in the paper.
  - If < 30%, L3 is a minor fidelity trade-off.

- **Which IndexReader concretion is hit?** Look for `SegmentReader`, `StandardDirectoryReader`, `FilterLeafReader` subclasses in the hot-class list.
  - Commit the exact concrete class names here. Phase 3 ports these and no others.

- **Which `Query` concretions?** Look for `TermQuery`, `BooleanQuery`, `PhraseQuery`, `BoostQuery`, `ConstantScoreQuery`, etc. in the hot list.
  - Commit the exact set. Phase 5 ports only these.

- **Which `Similarity` / `Scorer` concretions?** Expected: `BM25Similarity` + `BM25DocScorer` (or similar BM25-internal classes).
  - If anything else appears (e.g. `ClassicSimilarity`), Phase 4 must include it.

- **Which `Collector` concretions?** Expected: `TopScoreDocCollector`.
  - Confirm and commit.

- **Is there multi-threading?** Check if multiple threads appear as `sampledThread` in the execution events. DaCapo lusearch typically uses `-t` internally.
  - If multi-threaded, measurement design must account for it (thread-count parity with the C port). Record thread count here.

## 4. Intersection with the design brief §4 derived list

Cross-check each class in the design brief §4's derived list against the empirical hot list:

| Design brief §4 class | In hot class list? | Notes |
|---|---|---|
| `BytesRef` | yes/no | … |
| `IntsRef` | yes/no | … |
| `Term` | yes/no | … |
| `Document` | yes/no | … |
| `PriorityQueue` (base) | yes/no | … |
| `SimplifiedInvIndex` | n/a (replaces codec) | … |
| `Terms` | yes/no | … |
| `PostingsEnum` | yes/no | … |
| `IndexReader` | yes/no | abstract; check for concrete subclass instead |
| `DirectoryReader` | yes/no | … |
| `StandardDirectoryReader` | yes/no | … |
| `LeafReader` | yes/no | … |
| `SegmentReader` | yes/no | … |
| `Similarity` | yes/no | abstract |
| `BM25Similarity` | yes/no | … |
| `SimScorer` | yes/no | … |
| `BM25Scorer` | yes/no | nested class may appear as `BM25Similarity$BM25Scorer` |
| `CollectionStatistics` | yes/no | … |
| `TermStatistics` | yes/no | … |
| `Query` | n/a | abstract |
| `TermQuery` | yes/no | … |
| `BooleanQuery` | yes/no | … |
| `BooleanClause` | yes/no | … |
| `Weight` | n/a | abstract |
| `TermWeight` | yes/no | nested in TermQuery |
| `BooleanWeight` | yes/no | nested in BooleanQuery |
| `Scorer` | n/a | abstract |
| `TermScorer` | yes/no | … |
| `BooleanScorer` | yes/no | … |
| `IndexSearcher` | yes/no | … |
| `Collector` | n/a | abstract |
| `TopScoreDocCollector` | yes/no | … |
| `TopDocs` | yes/no | … |
| `ScoreDoc` | yes/no | … |
| `HitQueue` | yes/no | … |

**Action for the implementer:** fill in the yes/no column from `/tmp/hot-classes.txt` generated in Step 1. Note any additions (classes in the hot list not in the design brief) in a separate list below this table.

## 5. Additional hot classes not in the design brief

List classes in `/tmp/hot-classes.txt` whose names do not appear in §4 of the design brief. These are surprises — each one is a scope-expansion decision for the relevant phase.

**Action for the implementer:** enumerate these here. For each, suggest which phase should own it (or "defer until needed").

## 6. Revisions to the phased plan

Based on the empirical data above, list any revisions to the design brief's §9 phase assignments:

- Which phases add classes that weren't originally planned?
- Which planned classes turn out not to be hot (demoted to cold per `PORT_POLICY.md`)?
- Any concretions that need to be added (e.g. `PhraseQuery` if the traces show it)?

This section is Phase-0-final. Subsequent phases update the per-phase plan, not this one.
````

- [ ] **Step 3: Fill in the actionable sections**

The document has explicit "Action for the implementer" callouts in §1, §2, §3, §4, §5, §6. Do those — don't just leave them as TODOs. Each action reads from the `profiling/` directory and pastes the real output into the document. Then commit the filled-in version.

If any "Action" turns up an unexpected result (e.g. analyzer layer IS hot), stop and escalate to the controller — this is a scope-changing finding.

- [ ] **Step 4: Commit the filled-in `REACHABLE_SET.md`**

```bash
git add cpp-lusearch/REACHABLE_SET.md
git commit -m "cpp-lusearch: empirical reachable set from DaCapo lusearch default traces"
```

---

## Task 8: Write `PORT_POLICY.md` — hot-path-full / cold-path-stub policy

**Files:**
- Create: `cpp-lusearch/PORT_POLICY.md`

- [ ] **Step 1: Write `PORT_POLICY.md`**

Create `cpp-lusearch/PORT_POLICY.md`:

````markdown
# cpp-lusearch — Port Policy

**For every Lucene class in `REACHABLE_SET.md`, decide per method: fully port, stub, or skip. This document sets the policy.**

## Hot vs cold classification

A **method** is hot if it has ≥ 10 execution samples in `profiling/method-sample-lucene.txt`. Otherwise it is cold.

A **class** is hot if any of its methods is hot.

## Porting policy

**Rule 1 — Hot method: port it fully.**
- Algorithm body transliterated from upstream Lucene 9.x Java source (not from `c-lusearch/` — c-lusearch's algorithms are a simplified BM25, not the Lucene pipeline).
- `shared_ptr` for all heap-allocated object references per the design brief §7.
- Virtual stays virtual. No `final`.
- Must produce byte-compatible output relative to Java Lucene for all inputs exercised by DaCapo lusearch default.

**Rule 2 — Cold method on a hot class: stub with minimal implementation.**
- A reasonable "default" body that the Java class would accept. Example: a `getBoost()` that returns `1.0f` when the Java default is `1.0f`.
- Must not throw — cold methods are still callable on the validation path; they just don't dominate.
- If a stub turns out to be wrong (validation fails because a cold method actually matters at default size), promote it to Rule 1 in the phase that discovers the breakage.

**Rule 3 — Cold method on a hot class where the Java default behavior is complex: minimal-throw stub.**
- `throw std::runtime_error("<Class>::<method>: cold path not ported; see PORT_POLICY.md rule 3")`.
- Use when a "reasonable default" isn't cheap. The throw tells the implementer the stub was hit and must be promoted.
- Must not be used on a method that might be called from the hot path silently — use Rule 2 there.

**Rule 4 — Class not in `REACHABLE_SET.md`: skip.**
- Do not port. If a future phase finds such a class referenced from a hot-method signature (e.g. a parameter type), either inline-substitute (replace the type with a simpler one) or promote the class to "skip → stub" — either way, update `REACHABLE_SET.md` in the same commit.

## Threshold rationale

Why 10 samples (≈ 200ms of CPU time)?

- JFR's default execution sample rate is 20ms.
- A default-size DaCapo lusearch run is ~30–60s.
- 10 samples is ~1/3% of the run — easily resolved from noise.
- Below 10: could be JIT warmup, startup code, or one-shot paths. Cold.

Adjust the threshold later only if Phase 5+ finds too many methods stubbed (↓ threshold) or too many ported that don't matter (↑ threshold).

## When to revisit

Every phase's implementation plan references this policy. If a phase finds:
- A stub (Rule 2 or 3) is actually called with Rule 1 frequency → promote the method.
- A ported method (Rule 1) is actually cold at default → note in the phase-complete report; consider demotion.
- A class in the hot list turns out to have all-cold methods at the observed sample resolution → note; still port per Rule 1 because the class is hot by definition.

## Paper disclosure

The paper's methods section discloses this policy explicitly:

> "Lucene classes reachable from DaCapo lusearch at default size are ported according to a hot-method threshold (≥ 10 JFR execution samples at 20ms intervals). Hot methods are transliterated from Java; cold methods on hot classes are stubbed with minimal defaults or minimal-throw assertions; classes not reached by any sample are not ported. This scoping is documented per-class in `cpp-lusearch/REACHABLE_SET.md`."
````

- [ ] **Step 2: Commit**

```bash
git add cpp-lusearch/PORT_POLICY.md
git commit -m "cpp-lusearch: hot-path-full / cold-path-stub port policy"
```

---

## Task 9: Adapt `test_lusearch_equivalence.py` — default-primary, small-sanity

**Files:**
- Create: `cpp-lusearch/test_lusearch_equivalence.py`

The equivalence test framework is adapted from c-lusearch but re-scoped: default size is the primary gate (pass is mandatory in Phase 7); small is a sanity check (not mandatory, but wired up); large is skipped entirely and left out of the test file.

- [ ] **Step 1: Write the adapted test file**

Create `cpp-lusearch/test_lusearch_equivalence.py`:

```python
"""Equivalence tests: cpp-lusearch vs Java Lucene BM25 search results.

Adapted from c-lusearch/test_lusearch_equivalence.py.

Primary gate: DEFAULT size. Phase 7 (integration) must make this pass.
Sanity check: SMALL size — wired up but not a hard gate.
Large size: not tested here — that's a follow-up after Phase 7.

All tests are skipped at module level until Phase 7 unsets pytestmark.
"""
import subprocess
from pathlib import Path
from collections import defaultdict

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java, load_tsv, sha256_file, write_metadata,
    save_test_output, save_diff_report, kendall_tau,
)

# Phase 0: cpp-lusearch is a stub. Remove this skip in Phase 7.
pytestmark = pytest.mark.skip(
    reason="cpp-lusearch Phase 0 stub — Lucene port not yet implemented"
)

BENCHMARK_DIR = Path(__file__).parent
LUSEARCH_BIN = BENCHMARK_DIR / "lusearch"
LUINDEX_DIR = BENCHMARKS_DIR / "c-luindex"
C_LUSEARCH_DIR = BENCHMARKS_DIR / "c-lusearch"
LUCENE_LIB = C_LUSEARCH_DIR / "lib"  # reuse c-lusearch's jar staging
GOLDEN_DIR = C_LUSEARCH_DIR / "golden"
QUERY_DIR = C_LUSEARCH_DIR / "data" / "queries"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

# Default-size query count matches c-lusearch's default; small uses fewer.
SMALL_QUERY_SETS = 10
DEFAULT_QUERY_SETS = 2048

# Thresholds — identical to c-lusearch at Phase 7 entry. The cpp port
# is expected to be at least as faithful as c-lusearch, so these can be
# tightened after Phase 7 confirms baseline behavior.
HIT_MISS_AGREEMENT_MIN = 0.80
TOP10_OVERLAP_MIN = 0.35
KENDALL_TAU_MIN = 0.5
SCORE_RELATIVE_ERROR_MAX = 1.50
ZERO_HIT_AGREEMENT_MIN = 0.80


def _ensure_index(size):
    """Ensure c-luindex index exists for the requested size."""
    if size == "small":
        index_dir = LUINDEX_DIR / "index"
    elif size == "default":
        index_dir = LUINDEX_DIR / "index-default"
    else:
        pytest.skip(f"unsupported size for cpp-lusearch equivalence: {size}")
    index_bin = index_dir / "index.bin"
    if not index_bin.exists():
        subprocess.run(["make", "-C", str(LUINDEX_DIR)], check=True, capture_output=True)
        luindex_bin = LUINDEX_DIR / "luindex"
        if not luindex_bin.exists():
            pytest.skip("Cannot build c-luindex")
        cmd = [str(luindex_bin), "-s", size]
        if size != "small":
            cmd += ["--output", str(index_dir.name)]
        subprocess.run(cmd, check=True, capture_output=True, cwd=str(LUINDEX_DIR))
    if not index_bin.exists():
        pytest.skip(f"c-luindex {size} index not found")
    return index_dir


def _ensure_cpp_binary():
    """Ensure cpp-lusearch binary is built."""
    if not LUSEARCH_BIN.exists():
        subprocess.run(
            ["cmake", "--build", str(BENCHMARKS_DIR / "build"),
             "-j", "--target", "lusearch"],
            check=True, capture_output=True,
        )
    if not LUSEARCH_BIN.exists():
        pytest.skip("cpp-lusearch binary not found after build")


def _run_cpp_lusearch(tmp_path, size, num_sets):
    """Run cpp-lusearch at the given size and return path to output."""
    _ensure_cpp_binary()
    index_dir = _ensure_index(size)
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    result = subprocess.run(
        [str(LUSEARCH_BIN), "--index", str(index_dir),
         "--queries", str(QUERY_DIR), "-q", str(num_sets),
         "-t", "1", "--output", str(scratch)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"cpp-lusearch failed:\n{result.stderr}\n{result.stdout}")
    out_file = scratch / "lusearch.out0"
    if not out_file.exists():
        raise RuntimeError(f"cpp-lusearch did not produce {out_file}")
    return out_file


def _parse_cpp_results(out_path):
    """Parse lusearch.out0 TSV into {term_lower: [(rank, doc_id, score), ...]}."""
    results = defaultdict(list)
    with open(out_path) as f:
        for line in f:
            line = line.rstrip("\n")
            parts = line.split("\t")
            if len(parts) < 3:
                continue
            term = parts[1].lower()
            rank = int(parts[2])
            if rank == 0:
                if term not in results:
                    results[term] = []
            else:
                doc_id = int(parts[3])
                score = float(parts[4])
                results[term].append((rank, doc_id, score))
    return results


def _parse_java_results(tsv_path):
    """Parse golden TSV into {term_lower: [(rank, doc_id, score), ...]}."""
    results = {}
    rows = load_tsv(tsv_path)
    current_term = None
    current_results = []
    for row in rows:
        term = row["term"].lower()
        rank_str = row["rank"]
        if term != current_term:
            if current_term is not None and current_term not in results:
                results[current_term] = current_results
            current_term = term
            current_results = []
        if rank_str == "0" or not rank_str:
            pass
        else:
            doc_id = int(row["doc_id"])
            score = float(row["score"])
            rank = int(rank_str)
            current_results.append((rank, doc_id, score))
    if current_term is not None and current_term not in results:
        results[current_term] = current_results
    return results


# ── Size-parametrized fixtures ────────────────────────────────────────────────
# "default" is the primary gate; "small" is a sanity check.

@pytest.fixture(scope="module", params=["default", "small"], ids=["default", "small"])
def size(request):
    return request.param


@pytest.fixture(scope="module")
def num_query_sets(size):
    return DEFAULT_QUERY_SETS if size == "default" else SMALL_QUERY_SETS


@pytest.fixture(scope="module")
def golden_results(size):
    # The golden TSV is produced by c-lusearch's Java reference. We reuse it.
    golden_path = GOLDEN_DIR / f"search_results_{size}.tsv"
    if not golden_path.exists():
        # Fall back to the size-agnostic golden for small (c-lusearch's convention)
        golden_path = GOLDEN_DIR / "search_results.tsv"
    if not golden_path.exists():
        pytest.skip(f"Golden file not found for size={size}. "
                    "Regenerate via c-lusearch/test_lusearch_equivalence.py --regenerate")
    return _parse_java_results(golden_path)


@pytest.fixture(scope="module")
def cpp_results(tmp_path_factory, size, num_query_sets):
    tmp = tmp_path_factory.mktemp(f"cpp_lusearch_{size}")
    out_path = _run_cpp_lusearch(tmp, size, num_query_sets)
    return _parse_cpp_results(out_path), out_path


@pytest.fixture(scope="module")
def paired_terms(golden_results, cpp_results):
    c, _ = cpp_results
    java = golden_results
    c_terms = set(c.keys())
    java_terms = set(java.keys())
    common = c_terms & java_terms
    return {
        "c": c,
        "java": java,
        "common": common,
        "c_only": c_terms - java_terms,
        "java_only": java_terms - c_terms,
    }


# ── Tests (parametrized on size) ──────────────────────────────────────────────

def test_query_count(paired_terms):
    data = paired_terms
    c_total = len(data["c"])
    java_total = len(data["java"])
    common_pct = len(data["common"]) / max(c_total, java_total, 1)
    assert common_pct >= 0.75, (
        f"Query term overlap too low: {common_pct:.3f} "
        f"(cpp={c_total}, Java={java_total}, common={len(data['common'])})"
    )


def test_hit_miss_agreement(paired_terms):
    data = paired_terms
    c, java = data["c"], data["java"]
    common = [t for t in data["common"] if t == t.lower() and t.isalpha()]
    if not common:
        pytest.skip("No common lowercase terms")
    agree = sum(1 for term in common if bool(c[term]) == bool(java[term]))
    agreement = agree / len(common)
    assert agreement >= HIT_MISS_AGREEMENT_MIN, (
        f"Hit/miss agreement {agreement:.4f} < {HIT_MISS_AGREEMENT_MIN}"
    )


def test_top10_doc_overlap(paired_terms):
    data = paired_terms
    c, java = data["c"], data["java"]
    overlaps = []
    for term in data["common"]:
        c_docs = [r[1] for r in c[term]]
        j_docs = [r[1] for r in java[term]]
        if not c_docs and not j_docs:
            continue
        if not c_docs or not j_docs:
            overlaps.append(0.0)
            continue
        overlap = len(set(c_docs) & set(j_docs)) / max(len(set(c_docs) | set(j_docs)), 1)
        overlaps.append(overlap)
    if not overlaps:
        pytest.skip("No terms with hits in both")
    avg = sum(overlaps) / len(overlaps)
    assert avg >= TOP10_OVERLAP_MIN


def test_ranking_correlation(paired_terms):
    data = paired_terms
    c, java = data["c"], data["java"]
    taus = []
    for term in data["common"]:
        c_docs = [r[1] for r in c[term]]
        j_docs = [r[1] for r in java[term]]
        common_docs = set(c_docs) & set(j_docs)
        if len(common_docs) < 2:
            continue
        c_ranked = [d for d in c_docs if d in common_docs]
        j_ranked = [d for d in j_docs if d in common_docs]
        taus.append(kendall_tau(c_ranked, j_ranked))
    if not taus:
        pytest.skip("Not enough shared results for rank correlation")
    avg = sum(taus) / len(taus)
    assert avg >= KENDALL_TAU_MIN


def test_score_proximity(paired_terms):
    data = paired_terms
    c, java = data["c"], data["java"]
    errors = []
    for term in data["common"]:
        c_by_doc = {r[1]: r[2] for r in c[term]}
        j_by_doc = {r[1]: r[2] for r in java[term]}
        for doc_id in set(c_by_doc) & set(j_by_doc):
            j_score = j_by_doc[doc_id]
            if j_score == 0:
                continue
            errors.append(abs(c_by_doc[doc_id] - j_score) / abs(j_score))
    if not errors:
        pytest.skip("No shared (term, doc) pairs for score comparison")
    avg = sum(errors) / len(errors)
    assert avg <= SCORE_RELATIVE_ERROR_MAX


def test_zero_hit_terms(paired_terms):
    data = paired_terms
    c, java = data["c"], data["java"]
    common_lc = [t for t in data["common"] if t == t.lower() and t.isalpha()]
    c_zero = [t for t in common_lc if not c[t]]
    if not c_zero:
        pytest.skip("No zero-hit terms in cpp results")
    agree = sum(1 for t in c_zero if not java[t])
    agreement = agree / len(c_zero)
    assert agreement >= ZERO_HIT_AGREEMENT_MIN
```

- [ ] **Step 2: Verify pytest discovers and skips**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
pytest -q test_lusearch_equivalence.py 2>&1 | tail -10
```

Expected output: `12 skipped` (6 tests × 2 sizes = 12 test IDs), `0 failed`.

If pytest errors on import, fix imports — the imports must match what `conftest.py` exports.

- [ ] **Step 3: Commit**

```bash
git add cpp-lusearch/test_lusearch_equivalence.py
git commit -m "cpp-lusearch: equivalence test framework, default-primary, Phase 7 unskips"
```

---

## Task 10: Stub `cpp-common/lucene/` subdirectory

**Files:**
- Create: `cpp-common/lucene/CMakeLists.txt`
- Modify: `cpp-common/CMakeLists.txt`

- [ ] **Step 1: Create the placeholder `cpp-common/lucene/CMakeLists.txt`**

```cmake
# cpp-common/lucene — shared Lucene class graph used by cpp-lusearch
# (and, eventually, cpp-luindex if that port is later pursued).
#
# Phase 0: empty. Phase 1 adds BytesRef, IntsRef, Term, Document,
# and a templated PriorityQueue used as HitQueue's base. See the
# cpp-lusearch design brief §4 and REACHABLE_SET.md for scope.
```

- [ ] **Step 2: Add guarded `add_subdirectory(lucene)` to `cpp-common/CMakeLists.txt`**

Append at the bottom of `cpp-common/CMakeLists.txt`:

```cmake
# cpp-common/lucene — filled in during cpp-lusearch Phase 1. Guarded so
# the tree builds even if the lucene/ subdir is absent.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lucene/CMakeLists.txt")
  add_subdirectory(lucene)
endif()
```

- [ ] **Step 3: Verify CMake still configures cleanly**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -5
```

Expected: `-- Generating done` with no warnings.

- [ ] **Step 4: Commit**

```bash
git add cpp-common/lucene/CMakeLists.txt cpp-common/CMakeLists.txt
git commit -m "cpp-common/lucene: stub subdirectory (Phase 1 fills in)"
```

---

## Task 11: Final verification

**Files:** no code changes — verification only.

- [ ] **Step 1: Clean rebuild scoped to cpp-* targets**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -5
cmake --build build -j --target \
    cpp_common_test_alloc_track cpp_common_test_mallinfo_check cpp_common_test_bench_driver \
    biojava_a1 biojava_a3 \
    cpp_biojava_a1_test_fasta cpp_biojava_a1_test_properties cpp_biojava_a1_test_formatter \
    cpp_biojava_a3_test_compound_interning \
    lusearch 2>&1 | tail -10
```

Expected: all targets build without warnings.

- [ ] **Step 2: Run cpp-* unit-test suite**

```bash
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R 'cpp_(common|biojava)' --output-on-failure 2>&1 | tail -10
```

Expected: 7 tests pass (3 cpp-common + 3 cpp-biojava/a1 + 1 cpp-biojava/a3).

- [ ] **Step 3: Smoke-test cpp-lusearch stub at default size**

```bash
bin=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/lusearch
"$bin" -s default 2>&1
echo "---"
"$bin" -s default --alloc-stats 2>&1
echo "exit: $?"
```

Expected: "not yet implemented" message + alloc stats on `--alloc-stats`; exit 0.

- [ ] **Step 4: Verify pytest skip**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
pytest -q test_lusearch_equivalence.py 2>&1 | tail -5
```

Expected: `12 skipped`, `0 passed`, `0 failed`.

- [ ] **Step 5: Verify harness yaml parses `lusearch-cpp`**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
python3 -c "
import yaml
entries = yaml.safe_load(open('perf_harness/benchmarks.yaml'))
names = [e['name'] for e in entries]
assert 'lusearch-cpp' in names
print('OK')
"
```

Expected: `OK`.

- [ ] **Step 6: Spot-check empirical artifacts**

```bash
ls -la /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/profiling/
head -20 /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/profiling/method-sample-lucene.txt
grep -c "yes" /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/REACHABLE_SET.md
```

Expected: `class-load-default.jfr`, `class-load-default.txt`, `class-load-lucene.txt`, `method-sample-default.jfr`, `method-sample-lucene.txt` all present. `method-sample-lucene.txt` first 20 lines show ranked hot methods. `REACHABLE_SET.md` has `yes` entries in the §4 intersection table (not all `yes/no` left as placeholder).

If the grep for `yes` returns 0 hits, §4 was not actually filled in — escalate.

- [ ] **Step 7: Final commit (only if a verification step required a fix)**

```bash
git status
git log --oneline 903179a..HEAD
```

Expected: clean status, ~10 commits from Tasks 1–10.

---

## Self-review — spec coverage

Phase 0 deliverables from the design brief §9, against this plan:

- **Set up `cpp-lusearch/` skeleton + CMake** — Tasks 1, 2.
- **`benchmarks.yaml` entry** — Task 3.
- **Document c-luindex binary format** — Task 4.
- **JFR class-load profiling on Java DaCapo lusearch at default size** — Task 5 (promoted from "deferred" to in-phase per user direction 2026-04-23).
- **JFR method-sampling profile at default size** — Task 6 (likewise promoted).
- **Consolidated empirical scope document** — Task 7 (`REACHABLE_SET.md`).
- **Port policy document** — Task 8 (`PORT_POLICY.md`, new per user direction).
- **Adapt `test_lusearch_equivalence.py`, default-primary** — Task 9.
- **Stub `cpp-common/lucene/`** — Task 10.
- **Final verification** — Task 11.

## Self-review — placeholder scan

- `REACHABLE_SET.md` contains "Action for the implementer" blocks that explicitly require the implementer to paste empirical output. These are not `TODO`s — they are steps with concrete input (run this pipeline) and concrete output (paste here). Each action has a failure mode (escalate if X).
- No `TBD` / `TODO` / `"similar to Task N"` elsewhere.
- Every code/command step has exact content.

## Self-review — type consistency

- Library names (`cpp_common_alloc_track`, `cpp_common_mallinfo_check`) match cpp-common plan.
- Target name `lusearch` used consistently.
- Yaml entry name `lusearch-cpp` matches design brief §11.
- Test file parametrizes on `size` with values `["default", "small"]` — default listed first to match "default is primary" posture.

## Open items intentionally deferred past Phase 0

- **Large-size validation** — test file doesn't cover `large`. Added as a follow-up after Phase 7 if results warrant.
- **Golden TSV regeneration at default size** — Task 9 assumes `search_results_default.tsv` exists; if not, the test falls back to `search_results.tsv` and skips cleanly. Regenerating goldens is a one-time manual step documented in c-lusearch/test_lusearch_equivalence.py, not a Phase 0 action.
- **`BENCH_CPP_TRACK_ALLOCS` env var support** — deferred from cpp-common plan; cpp-lusearch inherits the `--alloc-stats`-only toggle.
- **Any Lucene class implementation** — Phases 1–7.
- **Multi-threaded query partitioning** — Task 7's `REACHABLE_SET.md` §3 records whether DaCapo lusearch multi-threads at default; Phase 5 or 6 decides what to do about it.
