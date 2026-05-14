# cpp-luindex / cpp-lusearch Fair-Perf Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Bring cpp-luindex/cpp-lusearch within striking distance of Java DaCapo luindex on the same workload, so the GC-vs-malloc comparison the thesis claims is actually about memory management — not about Debug builds, shared_ptr atomics, or std::vector deep copies.

**Architecture:** Four tiers, each independently shippable. Tier A is configuration-only (rebuild Release + match Java's structural config) and pays back the largest single factor (5–20×). Tier B is a contained idiom refactor in `cpp-common/lucene` (arena-backed `BytesRef` + targeted shared_ptr → unique_ptr in FST/BlockTree hot paths). **Tier B+** closes the residual gap to ≤1.5× via parallel `DocumentsWriterPerThread`s, tokenizer hot-path char[] reuse, and PGO. Tier C is methodology — the perf-harness, statistical reporting, and comparison-fairness doc that lets numbers be defended.

**Tech Stack:** CMake (Release/-O3/-DNDEBUG/+LTO), C++17 (std::pmr::monotonic_buffer_resource for the arena, std::unique_ptr for owned graphs), Apache Lucene 9.7.0 jars (matched configuration), pytest harness, hyperfine for wall-clock measurement.

---

## Operating principles (read first)

1. **Fairness comes from controlled variables, not from "make cpp as fast as Java."** Each Tier A/B task either (a) eliminates a measurement artifact (Debug build, no warmup), (b) closes a structural gap that's not about memory management (segment merging, multi-threaded indexing), or (c) removes an idiom cost that exists only because cpp transliterated Java semantics literally (shared_ptr atomics, BytesRef deep copies). Anything outside those categories is performance optimization beyond fairness — flag it, but don't slip it into this plan.
2. **No fairness claim without a perf harness.** Task 1 ships a measurement harness BEFORE any optimization. Every later task is gated on "harness number moved by ≥X%" — not "I think this should be faster."
3. **Phase 9 invariants must hold throughout.** After every Tier B task, run `make test-cpp-luindex-phase9` — the four-way bit-exact equivalence on the canonical small corpus. Any regression there means the optimization changed semantics. Stop and revert.
4. **Cheapest fix first.** Task 1 (Release build) alone may close most of the gap. Re-measure after every task; declare "good enough" when the gap is small enough to defend in the thesis.

## File structure after this plan

```
docs/superpowers/plans/2026-04-28-cpp-luindex-fair-perf.md      (this plan)

# Tier A — config + measurement
build-release/                                                   (Release build dir — gitignored)
cpp-luindex/perf_harness/run_index_bench.sh                     (T2 — Java + cpp luindex bench runner)
cpp-luindex/perf_harness/run_search_bench.sh                    (T2 — Java + cpp lusearch bench runner)
cpp-luindex/PERF_BASELINE.md                                    (T2 — frozen baseline numbers)

# Tier B — idiom refactors
cpp-common/lucene/util/BytesArena.hpp/.cpp                      (T4 — bump-allocated UTF-8 byte arena)
cpp-common/lucene/BytesRef.hpp                                  (T4 — slice-into-arena variant)
cpp-common/lucene/util/fst/FSTCompiler.{hpp,cpp}                (T5 — shared_ptr<UnCompiledNode> → unique_ptr)
cpp-common/lucene/codecs/blocktree/Lucene90BlockTreeTermsWriter.cpp (T5 — PendingTerm/Block ownership)

# Tier C — methodology
cpp-luindex/PERF_FAIRNESS.md                                    (T8 — comparison methodology doc)
```

## Exit criterion

`make test-cpp-luindex-phase9` GREEN throughout. Plus, on the canonical default-size DaCapo luindex corpus (`dacapo-23.11-MR2-chopin/dat/luindex/enwiki-*`), at **matched configuration** (`NoMergePolicy` on both sides; cpp -O3 +LTO; Java with DaCapo-style warmup), measured cpp-luindex wallclock:

| Tier completed | Target ratio (cpp / Java) | Stretch |
|---|---|---|
| A only        | ≤ 5× (just from Release build flag) | ≤ 3× |
| A + B         | ≤ 2.5× (idiom tax removed) | ≤ 2× |
| A + B + B+    | **≤ 1.5×** (parallelism + tokenizer parity) | **≤ 1.0×** |

The user's standard is "as fast or a little slower than the true benchmark" — that's the **Tier B+ target ≤1.5×**. AOT C++ vs JIT-warmed Java on Lucene-class workloads can plausibly reach that, but only with all the work in Tiers A, B, and B+ landed. Tier B alone won't get you there because the residual after idiom cleanup is dominated by parallelism + tokenizer hot-path costs.

If Tier B+ still leaves >1.5×, Tier C's per-component flame-graph attribution (`PERF_DEFAULT_RESULTS.md`) tells you whether the residual is honestly attributable to JIT-vs-AOT (fair to report) or to a remaining implementation gap (call out as future work).

**Honest caveat:** any of the Tier B+ tasks (parallel DWPT, TieredMergePolicy in cpp) is 1–2 weeks of work in its own right. If thesis time pressure makes them infeasible, the alternative is to **hold Java structurally constant to cpp** (Task 6 already does this for merge policy; analogous treatment for thread count) and accept that the comparison is "matched-configuration single-threaded" — which is still a valid GC-vs-malloc claim, just narrower.

---

# Tier A — Configuration & Measurement (Tasks 1–3)

These tasks must run in order. They produce numbers, not optimizations. They unlock everything else.

## Task 1: Release build infrastructure

**Files:**
- Modify: top-level `Makefile`
- Modify: `cpp-common/lucene/CMakeLists.txt` (add `INTERPROCEDURAL_OPTIMIZATION` toggle)
- Create: `.gitignore` entry for `build-release/`

**Why:** `build/CMakeCache.txt` currently has `CMAKE_BUILD_TYPE=Debug` (= `-g`, no opt). Release flags in the same cache are `-O3 -DNDEBUG`. Single biggest win.

- [ ] **Step 1: Verify current Debug build slowness baseline (pin number for later)**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
mkdir -p /tmp/bench_baseline
time ./cpp-luindex/cpp_luindex \
  --linedoc dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md \
  --output /tmp/bench_baseline/idx_debug
```

Record `real Xs` for the 500-doc small corpus. Expected (Debug): ~30–60 s.

- [ ] **Step 2: Stand up a Release build dir alongside Debug**

```bash
cmake -S . -B build-release \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
cmake --build build-release -j$(sysctl -n hw.logicalcpu) --target cpp_luindex cpp_lusearch
```

If LTO fails on macOS Clang, drop `-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON` and proceed without it. LTO is a cherry on top, not the win.

- [ ] **Step 3: Verify the Release binary is actually optimized**

```bash
file build-release/cpp-luindex/cpp_luindex 2>/dev/null || file ./cpp-luindex/cpp_luindex
otool -l ./cpp-luindex/cpp_luindex 2>/dev/null | grep -E "build_version|tools" | head -5
nm -a ./cpp-luindex/cpp_luindex 2>/dev/null | wc -l   # Debug usually has 10×+ more symbols
```

Expected: file is much smaller than Debug; symbol count drops by ≥5×.

Note: `cpp-luindex/CMakeLists.txt:36` sets `RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}` — so both Debug and Release builds clobber the same `cpp-luindex/cpp_luindex` path. Either remove that line for Release builds, or `cmake --build build-release` will overwrite the Debug binary in place. Cleanest fix: in `cpp-luindex/CMakeLists.txt`, change line 36 to write to `${CMAKE_BINARY_DIR}/cpp-luindex/` so each build dir has its own binary.

- [ ] **Step 4: Re-measure with Release on the 500-doc corpus**

```bash
rm -rf /tmp/bench_baseline/idx_release
time build-release/cpp-luindex/cpp_luindex \
  --linedoc dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md \
  --output /tmp/bench_baseline/idx_release
```

Expected: ≥5× speedup vs Step 1.

- [ ] **Step 5: Add a Makefile umbrella for the Release build**

Add to top-level `Makefile`:

```makefile
.PHONY: build-release
build-release:
	cmake -S benchmarks -B benchmarks/build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
	cmake --build benchmarks/build-release -j --target cpp_luindex cpp_lusearch
```

(Use TABs for the indented lines, not spaces.)

- [ ] **Step 6: Run the Phase 9 four-way gate against the Release binary**

```bash
make build-release
make test-cpp-luindex-phase9
```

Expected: 100% pass — Release build must not break correctness.

- [ ] **Step 7: Commit**

```bash
git add benchmarks/Makefile benchmarks/cpp-luindex/CMakeLists.txt benchmarks/.gitignore
git add Makefile  # if top-level Makefile in parent repo also touched
git commit -m "$(cat <<'EOF'
build: Release configuration for cpp-luindex/cpp-lusearch (T1, fair-perf)

Stands up a parallel Release build dir (-O3 -DNDEBUG, optional LTO) so
perf measurements stop being polluted by Debug-build -O0 overhead.
Phase 9 four-way gate still passes on the Release binary.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
EOF
)"
```

---

## Task 2: Perf harness — luindex throughput, three corpus sizes

**Files:**
- Create: `cpp-luindex/perf_harness/run_index_bench.sh`
- Create: `cpp-luindex/perf_harness/run_search_bench.sh`
- Create: `cpp-luindex/PERF_BASELINE.md`

**Why:** No optimization without measurement. Each later task is gated on "harness number moved." Pin the Release-build baseline now so we can prove deltas later.

- [ ] **Step 1: Write `cpp-luindex/perf_harness/run_index_bench.sh`**

```bash
#!/usr/bin/env bash
# Usage: run_index_bench.sh <corpus-name> [N_warmup] [N_measure]
# corpus-name: smoke | small | intermediate | default
#   smoke         = enwiki-anarchism-abydos.md only          (~500 docs)
#   small         = same as smoke (matches Phase 9 small)
#   intermediate  = small + enwiki-abydos-copleston.md       (~5500 docs)
#   default       = both + enwiki-1.txt + enwiki-2.txt       (~2.93M docs)
#
# Emits per-tool per-iteration time as TSV:
#   tool\tcorpus\titeration\twallclock_seconds\tdocs\tindex_size_mb
# tool ∈ {java, cpp}
# Discard iteration 0 (warmup); report median of remaining.

set -euo pipefail
CORPUS="${1:?usage: $0 <smoke|small|intermediate|default>}"
N_WARMUP="${2:-1}"
N_MEASURE="${3:-3}"

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DAT="${REPO_ROOT}/dacapo-23.11-MR2-chopin/dat/luindex"
LUC="${REPO_ROOT}/dacapo-23.11-MR2-chopin/jar/lib/lucene"

case "$CORPUS" in
  smoke|small)        FILES=("${DAT}/enwiki-anarchism-abydos.md") ;;
  intermediate)       FILES=("${DAT}/enwiki-anarchism-abydos.md" "${DAT}/enwiki-abydos-copleston.md") ;;
  default)            FILES=("${DAT}/enwiki-anarchism-abydos.md" "${DAT}/enwiki-abydos-copleston.md" "${DAT}/enwiki-1.txt" "${DAT}/enwiki-2.txt") ;;
  *) echo "unknown corpus: $CORPUS" >&2; exit 2 ;;
esac

CPP_LUINDEX="${REPO_ROOT}/build-release/cpp-luindex/cpp_luindex"
[ -x "$CPP_LUINDEX" ] || CPP_LUINDEX="${REPO_ROOT}/cpp-luindex/cpp_luindex"
[ -x "$CPP_LUINDEX" ] || { echo "cpp_luindex not built" >&2; exit 3; }

JAVA_REF_OUT="${REPO_ROOT}/cpp-luindex/java_reference/out"
[ -d "$JAVA_REF_OUT" ] || { echo "java reference not built; run cpp-luindex/java_reference/build.sh" >&2; exit 3; }

# Java side: match cpp structural choices for fairness — NoMergePolicy + single thread.
# DaCapoIndexBuilder already uses single-thread; need to add NoMergePolicy. We'll
# rely on the version updated by Task 6 (or run a dedicated bench builder).
JAVA_CP="${JAVA_REF_OUT}:${LUC}/lucene-core-9.7.0-SNAPSHOT.jar:${LUC}/lucene-queryparser-9.7.0-SNAPSHOT.jar"

print_row() {
  local tool="$1" iter="$2" t="$3" docs="$4" sz="$5"
  printf '%s\t%s\t%d\t%.3f\t%d\t%d\n' "$tool" "$CORPUS" "$iter" "$t" "$docs" "$sz"
}

echo -e "tool\tcorpus\titeration\twallclock_seconds\tdocs\tindex_size_mb"

for ((i=0; i<N_WARMUP+N_MEASURE; i++)); do
  for tool in java cpp; do
    out="/tmp/bench_${tool}_${CORPUS}_${i}"
    rm -rf "$out"; mkdir -p "$out"
    if [ "$tool" = "java" ]; then
      cmd=(java -cp "$JAVA_CP" DaCapoIndexBuilder "$out" "${FILES[@]}")
    else
      cmd=("$CPP_LUINDEX" --output "$out" --linedoc "${FILES[@]}")
    fi
    start=$(date +%s.%N)
    "${cmd[@]}" >/dev/null 2>&1
    end=$(date +%s.%N)
    elapsed=$(awk "BEGIN{print $end-$start}")
    docs=$( [ "$tool" = "java" ] && grep -c $'\t' "${FILES[@]}" | awk -F: '{s+=$NF} END{print s}' || echo "?" )
    sz=$(du -sm "$out" | awk '{print $1}')
    print_row "$tool" "$i" "$elapsed" "$docs" "$sz"
  done
done
```

Mark executable: `chmod +x cpp-luindex/perf_harness/run_index_bench.sh`.

- [ ] **Step 2: Write `cpp-luindex/perf_harness/run_search_bench.sh` (analogous)**

Same structure, but the workload is `cpp_lusearch -i <idx> --queries c-lusearch/data/queries -q 2048 -t 1 --field contents -o <out>` for cpp and `DumpTopDocs` for Java. Discard warmup, report median of measure runs.

- [ ] **Step 3: Run the harness on `smoke` and capture baseline numbers**

```bash
./cpp-luindex/perf_harness/run_index_bench.sh smoke 1 3 | tee /tmp/perf_baseline_smoke.tsv
./cpp-luindex/perf_harness/run_index_bench.sh intermediate 1 3 | tee /tmp/perf_baseline_intermediate.tsv
```

Expected (Release, post-Task 1): cpp/java wallclock ratio reported per-row. Median over the 3 measure runs is the headline number.

`default` is too slow at this stage to use as a regression gate — defer to Tier C.

- [ ] **Step 4: Write `cpp-luindex/PERF_BASELINE.md`**

```markdown
# cpp-luindex / cpp-lusearch Performance Baseline

Date: 2026-04-28
Build: Release (-O3 -DNDEBUG, LTO=<on|off>)
Host: <uname -a>
Methodology: 1 warmup iteration discarded, median of 3 measure runs.

## Indexing throughput

| Corpus       | docs    | java median (s) | cpp median (s) | cpp/java |
|--------------|---------|-----------------|----------------|----------|
| smoke        | 500     | <fill>          | <fill>         | <fill>   |
| intermediate | 5500    | <fill>          | <fill>         | <fill>   |

## Search throughput (2048 query sets, 1 thread)

| Corpus       | java median (s) | cpp median (s) | cpp/java |
|--------------|-----------------|----------------|----------|
| smoke        | <fill>          | <fill>         | <fill>   |
| intermediate | <fill>          | <fill>         | <fill>   |

## Notes

- Java baseline uses DaCapoIndexBuilder with NoMergePolicy + single-threaded
  IndexWriter to match cpp's structural choices. DaCapo's stock luindex.jar
  uses TieredMergePolicy; comparing to it conflates merge policy with memory
  management (see PERF_FAIRNESS.md).
- All numbers from build-release/, NOT the Debug build/.
```

- [ ] **Step 5: Commit**

```bash
git add cpp-luindex/perf_harness/ cpp-luindex/PERF_BASELINE.md
git commit -m "perf: cpp-luindex/cpp-lusearch baseline harness + numbers (T2, fair-perf)

3-iteration median (1 warmup) for smoke/intermediate corpora.
PERF_BASELINE.md is the regression gate every later task moves.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
"
```

---

## Task 3: DaCapo-style warmup on cpp-luindex

**Files:**
- Modify: `cpp-luindex/main.cpp` (add `-n N` flag for iteration count)

**Why:** DaCapo's Java luindex amortizes JIT warmup over `-n` iterations and reports the last one. cpp has no JIT but still has filesystem cache effects, ICache warmup, and (after Tier B) arena pre-allocation. For an apples-to-apples wallclock comparison, both sides need the same iteration model.

- [ ] **Step 1: Add `-n N` flag to cpp-luindex/main.cpp**

In the argv loop in `cpp-luindex/main.cpp` (search for the existing `--linedoc` / `--output` parser):

```cpp
} else if ((arg == "-n") && i + 1 < argc) {
  iterations = std::atoi(argv[++i]);
  if (iterations < 1) iterations = 1;
}
```

(`iterations` already exists per the help text — this just hooks it up. Confirm by reading the existing `usage()`.)

In `main()`, wrap the `runLuindex(opts)` call:

```cpp
int64_t finalCount = 0;
for (int it = 0; it < iterations; ++it) {
  // Wipe output dir between iterations so OpenMode::CREATE has clean state.
  std::filesystem::remove_all(opts.outputDir);
  std::filesystem::create_directories(opts.outputDir);
  finalCount = cppluindex::runLuindex(opts);
}
std::printf("Indexed %lld documents to %s (over %d iteration(s))\n",
            (long long)finalCount, opts.outputDir.c_str(), iterations);
```

- [ ] **Step 2: Update the perf harness to pass `-n` and report only the last iteration**

```bash
# in run_index_bench.sh, drop the outer for-loop and instead:
"$CPP_LUINDEX" --output "$out" --linedoc "${FILES[@]}" -n $((N_WARMUP+1))
```

Time only the last iteration via `-n` semantics: it's measured externally, but warmup happens inside the binary so the OS file cache is already hot when the measured iteration starts. Then run a single external `time` measurement of the binary at `-n 1` for the FINAL number, with the warmup data in /tmp/.

- [ ] **Step 3: Re-run baseline; pin updated numbers in PERF_BASELINE.md**

- [ ] **Step 4: Commit**

```bash
git add cpp-luindex/main.cpp cpp-luindex/perf_harness/ cpp-luindex/PERF_BASELINE.md
git commit -m "perf: cpp-luindex -n iteration count + DaCapo-style warmup (T3, fair-perf)"
```

---

# Tier B — Idiom Refactor (Tasks 4–6)

These three change implementation idioms inside `cpp-common/lucene/` to remove costs that exist only because the cpp port transliterated Java's reference semantics literally. None changes algorithm; all preserve Phase 9 bit-exact equivalence.

## Task 4: BytesRef arena allocator (slice-not-copy)

**Files:**
- Create: `cpp-common/lucene/util/BytesArena.hpp` + `.cpp`
- Modify: `cpp-common/lucene/BytesRef.hpp` + `.cpp` (add slice-mode constructor + new copy semantics)
- Modify: `cpp-common/lucene/CMakeLists.txt` (new lib `cpp_common_lucene_bytes_arena`)
- Modify: hot consumers (FSTCompiler, BlockTreeTermsWriter, IndexingChain) to allocate via arena
- Test: `cpp-common/lucene/test_bytes_arena_main.cpp`

**Why:** Java `BytesRef` is a `(byte[] bytes, int offset, int length)` slice into a shared array. cpp `BytesRef` owns its `std::vector<uint8_t>` — every `=`, every return-by-value triggers heap alloc + memcpy. Profiler will show this dominating (BlockTree compile, FST output concat, term hash). The systems-engineer's three FST UAFs in T8.5 were the price the cpp port paid for swapping in `std::vector` to "fix" the slice-into-shared-array semantics — the right answer is to keep slicing, but back it with a per-segment arena that outlives all slices.

**Approach:** Per-segment `BytesArena` (a bump allocator over `std::vector<uint8_t>`). `BytesRef` becomes `(BytesArena* arena, uint32_t offset, uint32_t length)` (the arena pointer is null for the existing owned-vector code path, so old call sites keep working unmodified). New API:

```cpp
BytesRef BytesArena::allocate(const uint8_t* src, size_t len);
BytesRef BytesArena::concat(const BytesRef& a, const BytesRef& b);
```

Slices created via the arena live until the arena is destroyed (one per segment-flush). Concurrent flushes get separate arenas.

- [ ] **Step 1: Write `BytesArena` API skeleton + a failing test**

```cpp
// cpp-common/lucene/test_bytes_arena_main.cpp
#include "util/BytesArena.hpp"
#include "BytesRef.hpp"
#include <cassert>
#include <cstring>

int main() {
  using namespace lucene;
  BytesArena a;

  uint8_t buf[5] = {'h','e','l','l','o'};
  BytesRef r = a.allocate(buf, 5);
  assert(r.length == 5);
  assert(std::memcmp(r.data(), "hello", 5) == 0);

  // Slice equality is value-equality.
  BytesRef r2 = a.allocate(buf, 5);
  assert(r == r2);

  // Concat returns a new slice.
  BytesRef cat = a.concat(r, r);
  assert(cat.length == 10);
  assert(std::memcmp(cat.data(), "hellohello", 10) == 0);
  return 0;
}
```

- [ ] **Step 2: Run, watch it fail (`BytesArena.hpp not found`)**

```bash
cmake --build build-release -j --target cpp_common_lucene_test_bytes_arena 2>&1 | tail -3
```

- [ ] **Step 3: Implement `BytesArena.hpp` + `.cpp`**

```cpp
// cpp-common/lucene/util/BytesArena.hpp
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include "../BytesRef.hpp"

namespace lucene {
class BytesArena {
 public:
  BytesArena();
  ~BytesArena();
  BytesArena(const BytesArena&) = delete;
  BytesArena& operator=(const BytesArena&) = delete;

  // Allocate len bytes; copies src in. Returned BytesRef remains valid
  // until *this is destroyed.
  BytesRef allocate(const uint8_t* src, size_t len);

  // Allocate len bytes uninitialized; caller fills via .data().
  BytesRef reserve(size_t len);

  // Concatenate a + b into a fresh slice within this arena.
  BytesRef concat(const BytesRef& a, const BytesRef& b);

  size_t bytesUsed() const { return cursor_; }

 private:
  // One-block bump allocator with growth (block doubles when full).
  std::vector<uint8_t> buf_;
  size_t cursor_ = 0;

  uint8_t* allocate_raw(size_t len);
};
}
```

```cpp
// cpp-common/lucene/util/BytesArena.cpp
#include "BytesArena.hpp"
#include <cstring>
#include <stdexcept>

namespace lucene {

BytesArena::BytesArena() {
  buf_.reserve(64 * 1024);   // start at 64KB
}
BytesArena::~BytesArena() = default;

uint8_t* BytesArena::allocate_raw(size_t len) {
  if (cursor_ + len > buf_.size()) {
    size_t needed = cursor_ + len;
    size_t newCap = buf_.empty() ? 64 * 1024 : buf_.size() * 2;
    while (newCap < needed) newCap *= 2;
    buf_.resize(newCap);
  }
  uint8_t* p = buf_.data() + cursor_;
  cursor_ += len;
  return p;
}

BytesRef BytesArena::allocate(const uint8_t* src, size_t len) {
  uint8_t* p = allocate_raw(len);
  if (len) std::memcpy(p, src, len);
  return BytesRef::fromArena(this, static_cast<uint32_t>(p - buf_.data()),
                             static_cast<uint32_t>(len));
}

BytesRef BytesArena::reserve(size_t len) {
  uint8_t* p = allocate_raw(len);
  return BytesRef::fromArena(this, static_cast<uint32_t>(p - buf_.data()),
                             static_cast<uint32_t>(len));
}

BytesRef BytesArena::concat(const BytesRef& a, const BytesRef& b) {
  size_t total = static_cast<size_t>(a.length) + static_cast<size_t>(b.length);
  uint8_t* p = allocate_raw(total);
  if (a.length) std::memcpy(p, a.data(), a.length);
  if (b.length) std::memcpy(p + a.length, b.data(), b.length);
  return BytesRef::fromArena(this, static_cast<uint32_t>(p - buf_.data()),
                             static_cast<uint32_t>(total));
}

}  // namespace lucene
```

- [ ] **Step 4: Extend `BytesRef` with arena slice mode (back-compat)**

`cpp-common/lucene/BytesRef.hpp`:

```cpp
class BytesArena;  // fwd

class BytesRef {
 public:
  // Existing owned-vector mode.
  std::vector<uint8_t> bytes;
  int offset;
  int length;

  // New slice mode. nullptr → owned mode (back-compat with all existing code).
  BytesArena* arena = nullptr;
  uint32_t arena_off = 0;

  // Existing constructors stay as-is.
  BytesRef();
  explicit BytesRef(int capacity);
  BytesRef(const std::vector<uint8_t>& b);
  BytesRef(const std::vector<uint8_t>& b, int off, int len);
  explicit BytesRef(const std::string& utf8);

  // New: arena slice constructor.
  static BytesRef fromArena(BytesArena* a, uint32_t off, uint32_t len);

  // data() returns a pointer to the live bytes regardless of mode.
  const uint8_t* data() const;

  // ... existing comparison ops as-is.
};
```

`cpp-common/lucene/BytesRef.cpp`:

```cpp
BytesRef BytesRef::fromArena(BytesArena* a, uint32_t off, uint32_t len) {
  BytesRef r;
  r.arena = a;
  r.arena_off = off;
  r.length = static_cast<int>(len);
  r.offset = 0;
  return r;
}

const uint8_t* BytesRef::data() const {
  if (arena) return arena_buf_(arena) + arena_off;
  return bytes.data() + offset;
}
```

(`arena_buf_` is a friend accessor on `BytesArena` returning `buf_.data()` — keeps the inline fast.)

Update `bytesEquals`, `compareTo`, `hashCode`, `utf8ToString` to call `data()` instead of `bytes.data() + offset`.

- [ ] **Step 5: Pass the test**

```bash
cmake --build build-release -j --target cpp_common_lucene_test_bytes_arena
./build-release/cpp-common/lucene/cpp_common_lucene_test_bytes_arena
echo "exit=$?"
```

Expected: exit 0.

- [ ] **Step 6: Wire one arena into `IndexingChain` per segment flush**

In `IndexingChain::flush()` (just before the `freqProxTermsWriter_->flush(...)` call):

```cpp
auto arena = std::make_shared<lucene::BytesArena>();
postingsState.bytesArena = arena.get();   // new field on SegmentWriteState
```

Wire it to `Lucene90BlockTreeTermsWriter` so its `PendingTerm`/`PendingBlock` allocations use `arena->allocate(...)` instead of `BytesRef(std::vector{...})`.

- [ ] **Step 7: Phase 9 gate must still pass**

```bash
make test-cpp-luindex-phase9
```

Expected: 100% (bit-exact equivalence preserved).

- [ ] **Step 8: Re-measure with the perf harness**

```bash
./cpp-luindex/perf_harness/run_index_bench.sh intermediate 1 3 | tee /tmp/perf_t4_intermediate.tsv
diff /tmp/perf_baseline_intermediate.tsv /tmp/perf_t4_intermediate.tsv
```

Update PERF_BASELINE.md with a "Post-T4 (BytesArena)" column.

- [ ] **Step 9: Commit**

```bash
git add cpp-common/lucene/util/BytesArena.{hpp,cpp} cpp-common/lucene/BytesRef.{hpp,cpp}
git add cpp-common/lucene/CMakeLists.txt cpp-common/lucene/test_bytes_arena_main.cpp
git add cpp-common/lucene/index/IndexingChain.cpp cpp-common/lucene/codecs/blocktree/Lucene90BlockTreeTermsWriter.cpp
git add cpp-luindex/PERF_BASELINE.md
git commit -m "perf: per-segment BytesArena slice allocator (T4, fair-perf)

Replaces the std::vector deep-copy semantics of BytesRef in BlockTree
+ FST hot paths with bump-allocated slices. Phase 9 bit-exact
equivalence preserved.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
"
```

---

## Task 5: shared_ptr → unique_ptr in FST + BlockTree ownership graphs

**Files:**
- Modify: `cpp-common/lucene/util/fst/FSTCompiler.hpp/.cpp` (`UnCompiledNode`, `CompiledNode`, `arcs_`)
- Modify: `cpp-common/lucene/codecs/blocktree/Lucene90BlockTreeTermsWriter.cpp` (`PendingEntry`, `PendingTerm`, `PendingBlock`, `subIndices`)

**Why:** These two subsystems use `std::shared_ptr<X>` everywhere because they were transliterated from Java references. Java references are not atomically refcounted — they're handle-pointers into HotSpot's heap with managed lifetime. cpp's `shared_ptr` is an atomic refcount on every copy/destroy. In FST's tight build loop (one ref-bump per arc, per term, per output) this is a dominant cost on -O3 builds. The systems-engineer's T8.5 fix turned `firstPendingTerm_` from a raw pointer into `shared_ptr<PendingTerm>` to dodge a UAF; the right fix is to make `pending_` own via `unique_ptr<PendingEntry>` and let everything else be raw observation pointers.

**Approach:** Single-owner graphs (the writer owns all pending entries; consumers observe them via raw pointers). For the FST, `frontier_` already owns via `unique_ptr<UnCompiledNode>`; the leak is `arc.uncompTarget` and `arc.compiledTarget` being raw pointers into vectors that resize. Switch to indices into a `std::deque<UnCompiledNode>` (no reallocation) or hand out stable IDs.

- [ ] **Step 1: Audit current `shared_ptr` use in `cpp-common/lucene/util/fst/`**

```bash
grep -rn "shared_ptr<" cpp-common/lucene/util/fst/ | tee /tmp/fst_sptr_audit.txt
wc -l /tmp/fst_sptr_audit.txt
```

For each occurrence, decide: owner (becomes `unique_ptr`), observer (becomes raw `*`), or genuine shared (stays `shared_ptr`).

- [ ] **Step 2: Convert `frontier_` arcs to use stable indices**

In `FSTCompiler.hpp`:

```cpp
struct Arc {
  int label;
  int targetIdx;          // index into frontier_, NOT raw pointer
  bool targetCompiled;
  CompiledNode* compiledTarget;   // observed, owned by compiledNodes_
  BytesRef output;
  BytesRef nextFinalOutput;
  bool isFinal;
};
```

Replace every `arc.uncompTarget` use with `frontier_[arc.targetIdx].get()`. Stable: indices don't invalidate on resize.

- [ ] **Step 3: Same treatment for `compiledNodes_`**

Switch `std::vector<std::unique_ptr<CompiledNode>>` → `std::deque<CompiledNode>` (push_back is reference-stable on `deque`). Hand out raw pointers to consumers.

- [ ] **Step 4: BlockTreeTermsWriter `pending_` ownership**

Currently `std::vector<std::shared_ptr<PendingEntry>>`. Change to `std::vector<std::unique_ptr<PendingEntry>>`. `firstPendingTerm_`/`lastPendingTerm_` go from `shared_ptr<PendingTerm>` (T8.5 dodge) to raw `PendingTerm*`. The UAF the systems-engineer fixed there was caused by erasing entries while raw observers existed; here we own via vector and ensure observers don't outlive the owner (they're consumed in `finish()` before any erasure).

- [ ] **Step 5: Phase 9 gate**

```bash
make build-release
make test-cpp-luindex-phase9
```

Expected: 100%.

- [ ] **Step 6: Re-measure**

```bash
./cpp-luindex/perf_harness/run_index_bench.sh intermediate 1 3 | tee /tmp/perf_t5_intermediate.tsv
```

Update PERF_BASELINE.md.

- [ ] **Step 7: Commit**

```bash
git add cpp-common/lucene/util/fst/FSTCompiler.{hpp,cpp}
git add cpp-common/lucene/codecs/blocktree/Lucene90BlockTreeTermsWriter.cpp
git add cpp-luindex/PERF_BASELINE.md
git commit -m "perf: drop shared_ptr atomics in FST + BlockTree hot paths (T5, fair-perf)

Single-owner graphs use unique_ptr / index-handles; observers use
raw pointers into reference-stable containers. Phase 9 still bit-exact.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
"
```

---

## Task 6: Match Java's structural choices on the Java side (the *fair* lever)

**Files:**
- Modify: `cpp-luindex/java_reference/DaCapoIndexBuilder.java`

**Why:** The biggest *unfair* gap right now is that DaCapo's stock `luindex.jar` uses `TieredMergePolicy` (merging segments aggressively during indexing) and parallel writer threads — both algorithmic choices, not memory-management choices. To compare GC vs malloc cleanly, hold the algorithm constant on both sides. Easier route: configure Java to match cpp's structural choices (no merging + single thread).

This is a one-file change to the Java reference indexer. Future work could go the other way (implement TieredMergePolicy + parallel DWPTs in cpp), but that's weeks of work and slips this plan.

- [ ] **Step 1: Add `NoMergePolicy` to `DaCapoIndexBuilder.java`**

```java
import org.apache.lucene.index.NoMergePolicy;
import org.apache.lucene.index.TieredMergePolicy;

// in main():
IndexWriterConfig cfg = new IndexWriterConfig(analyzer);
cfg.setOpenMode(OpenMode.CREATE);
cfg.setUseCompoundFile(false);
((TieredMergePolicy) cfg.getMergePolicy()).setNoCFSRatio(0.0);

// Phase fair-perf: match cpp-luindex's algorithmic structure.
// cpp doesn't merge; for the GC-vs-malloc comparison to be about memory
// management and not about merge policy, Java has to also not merge.
cfg.setMergePolicy(NoMergePolicy.INSTANCE);
```

- [ ] **Step 2: Add `--merging` opt-in flag for the original DaCapo behaviour**

A third command-line arg: `--merging` ⇒ keep TieredMergePolicy (the DaCapo default). Default behaviour ⇒ NoMergePolicy. Emit which mode is active to stderr so the perf harness can tag rows.

- [ ] **Step 3: Rebuild Java, re-run harness, update baseline**

```bash
bash cpp-luindex/java_reference/build.sh
./cpp-luindex/perf_harness/run_index_bench.sh intermediate 1 3 | tee /tmp/perf_t6_intermediate.tsv
```

- [ ] **Step 4: Phase 9 gate**

`make test-cpp-luindex-phase9` — expected 100%, since Phase 9 already runs against this Java config (which now matches cpp structurally).

- [ ] **Step 5: Commit**

```bash
git add cpp-luindex/java_reference/DaCapoIndexBuilder.java cpp-luindex/PERF_BASELINE.md
git commit -m "perf: Java reference matches cpp structural config (T6, fair-perf)

DaCapoIndexBuilder defaults to NoMergePolicy + single-thread to match
cpp-luindex. --merging flag opts back into TieredMergePolicy for
DaCapo-style measurements.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
"
```

---

# Tier B+ — Closing the residual gap to ≤1.5× (Tasks 7–9)

These are the harder, higher-leverage optimizations needed to hit the user's "as fast or a little slower" bar. Each is contained but non-trivial; budget a week per task.

## Task 7 (B+): Parallel `DocumentsWriterPerThread`s

**Files:**
- Modify: `cpp-common/lucene/index/DocumentsWriter.{hpp,cpp}` (multi-DWPT pool)
- Modify: `cpp-common/lucene/index/IndexWriter.{hpp,cpp}` (thread dispatch)
- Modify: `cpp-luindex/Luindex.cpp` (parallel addDocument from input file)
- Test: `cpp-common/lucene/test_parallel_indexing_main.cpp`

**Why:** Java IndexWriter pools N `DocumentsWriterPerThread`s; each indexer thread grabs a free DWPT, indexes a doc, releases it. cpp uses one DWPT, one indexer thread. This is THE biggest single algorithmic gap and is not about memory management. On a 10-core host, it's a 5–8× ceiling we currently leave on the floor.

**Approach:** A thread-safe pool of N DWPTs (default N = `std::thread::hardware_concurrency()`); a producer thread reads input lines and dispatches batches to a `concurrent_queue<Document>`; N consumer threads pull, index into their DWPT, return DWPT to pool. Flush is per-DWPT and the existing per-segment file naming (`_0`, `_1`, ...) already supports concurrent segments — that's why segments_N exists.

The Phase 9 invariant (bit-exact equivalence) holds because adding parallelism only changes the order in which segments are committed, not their contents. **However**, doc IDs *within* each segment change (different DWPTs see different document streams), so the harness's path-keyed comparison is the right invariant to lean on.

**Risk:** the deferred T8.5 "next-generation segment counter" bug bites here. cpp's `IndexWriter` doesn't write the next-generation counter into `segments_N`; with parallel DWPTs you get segments named `_0`, `_1`, `_2` from concurrent flushes. If two DWPTs race to grab the next segment name, you'd get duplicates. Fix: serialize `getNextSegmentName()` via a `std::mutex` on the IndexWriter and write the counter into `segments_N`.

- [ ] **Step 1: Audit current single-DWPT path**

```bash
grep -rn "DocumentsWriterPerThread\|getNextSegmentName\|DocumentsWriterFlushControl" cpp-common/lucene/index/ | head -30
```

Map out: who creates DWPT, who calls `addDocument`, who triggers flush. Right now it's a singleton.

- [ ] **Step 2: Fix the next-segment-name counter bug (deferred from T8.5)**

In `IndexWriter::commit()`, write the counter to `segments_N`. In Java this is `SegmentInfos.counter`. Reference the cpp `SegmentInfos::write` path (`cpp-common/lucene/index/SegmentInfos.cpp`); add a `counter_` field that increments on each `getNextSegmentName()` call. This is a prerequisite — without it, parallel DWPTs collide.

- [ ] **Step 3: Add a DWPT pool**

```cpp
// cpp-common/lucene/index/DocumentsWriterPool.hpp
class DocumentsWriterPool {
 public:
  DocumentsWriterPool(size_t numThreads, IndexWriter& iw);
  // Acquire a DWPT (blocks if all in use); returned to pool by ~Lease.
  struct Lease {
    DocumentsWriterPerThread* dwpt;
    DocumentsWriterPool* pool;
    ~Lease();
  };
  Lease acquire();
 private:
  std::mutex mu_;
  std::condition_variable cv_;
  std::vector<std::unique_ptr<DocumentsWriterPerThread>> all_;
  std::vector<DocumentsWriterPerThread*> free_;
};
```

- [ ] **Step 4: Add a thread-pool consumer in `Luindex.cpp`**

```cpp
const size_t N = std::thread::hardware_concurrency();
std::vector<std::thread> indexers;
for (size_t i = 0; i < N; ++i) {
  indexers.emplace_back([&]{
    while (auto doc = queue.pop()) {
      auto lease = pool.acquire();
      lease.dwpt->addDocument(*doc);
    }
  });
}
// producer: read line by line, parse linedoc, push Document
// joiners: wait for all indexers, then commit
```

- [ ] **Step 5: Add a `--threads N` flag to cpp-luindex/main.cpp**

Default N = `std::thread::hardware_concurrency()`. `-n 1` falls back to single-threaded path for Phase 9 equivalence runs.

- [ ] **Step 6: Phase 9 gate — single-threaded mode**

```bash
make build-release && make test-cpp-luindex-phase9
```

Phase 9 harness should pin `--threads 1` so it stays bit-exact. Confirm.

- [ ] **Step 7: Phase 9 gate — multi-threaded mode (path-keyed only)**

Add a parallel mode to `test_cpp_luindex_equivalence.py` that builds cpp_index with `--threads 8`. The 4-way diff still runs; with path-keyed comparison the rank/path/score tuples should still match. (DocIDs differ from single-thread but path is the canonical key.)

- [ ] **Step 8: Re-measure**

```bash
./cpp-luindex/perf_harness/run_index_bench.sh intermediate 1 3 | tee /tmp/perf_t7_intermediate.tsv
./cpp-luindex/perf_harness/run_index_bench.sh default 0 1 | tee /tmp/perf_t7_default.tsv
```

Expected: 5–8× speedup vs Tier B baseline on multi-core host.

- [ ] **Step 9: Commit**

```bash
git add cpp-common/lucene/index/DocumentsWriterPool.{hpp,cpp}
git add cpp-common/lucene/index/IndexWriter.{hpp,cpp} cpp-common/lucene/index/SegmentInfos.cpp
git add cpp-luindex/Luindex.cpp cpp-luindex/main.cpp
git add cpp-common/lucene/test_parallel_indexing_main.cpp cpp-common/lucene/CMakeLists.txt
git add cpp-luindex/PERF_BASELINE.md
git commit -m "perf: parallel DocumentsWriterPerThread pool (T7, fair-perf)

Closes the largest algorithmic gap to Java IndexWriter — N indexer
threads, per-DWPT segments. Phase 9 single-thread mode preserved
for bit-exact equivalence; multi-thread mode validated via
path-keyed equivalence. Includes the deferred next-segment-name
counter fix needed for parallel safety.

Co-Authored-By: Claude Opus 4.7 (1M context) <noreply@anthropic.com>
"
```

---

## Task 8 (B+): StandardTokenizer hot-path char[] reuse

**Files:**
- Modify: `cpp-common/lucene/analysis/standard/StandardTokenizer.cpp`
- Modify: `cpp-common/lucene/analysis/CharTermAttribute.{hpp,cpp}` (raw char buffer access)
- Modify: `cpp-common/lucene/index/FreqProxTermsWriterPerField.cpp` (term hash uses char* + len, not std::string)

**Why:** Profile the Tier B Release build with samply / Instruments and you'll see StandardTokenizer + the inversion path dominating remaining cycles. Each token currently allocates a fresh `std::string` for `CharTermAttribute::toString()`, then converts to `std::vector<uint8_t>` for the term hash, then back to `std::string` for the FST input — three heap allocations per token. Java keeps everything in a `char[]` slice with an `int length` and never allocates per token after warmup.

**Approach:** `CharTermAttribute` exposes `(const char* buf, int len)` as the canonical accessor. `StandardTokenizer` writes directly into a reusable buffer owned by the attribute. The term hash + FST consume `(buf, len)` directly, hashing without copying.

- [ ] **Step 1: Profile to confirm**

```bash
# macOS Instruments — Time Profiler against build-release/cpp-luindex/cpp_luindex
xcrun xctrace record --template "Time Profiler" --launch \
    -- build-release/cpp-luindex/cpp_luindex --linedoc \
       dacapo-23.11-MR2-chopin/dat/luindex/enwiki-abydos-copleston.md \
       --output /tmp/perf_t8_idx
```

Open the `.trace` file; expected: ≥30% in StandardTokenizer + std::string allocator paths.

- [ ] **Step 2: Add raw-buffer accessor to `CharTermAttribute`**

```cpp
// CharTermAttribute.hpp — new accessor alongside existing toString()
const char* termBuffer() const { return buffer_.data(); }
int termLength() const { return length_; }
```

- [ ] **Step 3: Update StandardTokenizer to write directly into the buffer**

Find the path in `cpp-common/lucene/analysis/standard/StandardTokenizer.cpp` that calls `attr->setEmpty().append(...)`. Replace with direct write into `attr->mutableBuffer(needed_len)` — analogous to Java's `CharTermAttribute.resizeBuffer(n)` / `setLength(n)`.

- [ ] **Step 4: FreqProxTermsHash consumes buf+len, not std::string**

In `FreqProxTermsWriterPerField::add(...)`, change the parameter from `const std::string&` to `(const uint8_t* utf8, int len)`. The term hash uses xxhash on the raw bytes, no allocation. The BlockTreeTermsWriter accepts a BytesArena slice (Task 4 dependency).

- [ ] **Step 5: Phase 9 gate**

`make test-cpp-luindex-phase9` — must still be 100% bit-exact.

- [ ] **Step 6: Re-profile, re-measure**

Update PERF_BASELINE.md.

- [ ] **Step 7: Commit**

---

## Task 9 (B+, optional): PGO (profile-guided optimization)

**Files:**
- Modify: top-level `Makefile` (PGO target)

**Why:** After all the algorithmic work, PGO buys another 5–15% by letting the compiler inline hot paths it couldn't statically prove. Cheap to set up, cheaper to execute, but only worth it once the rest of the gap is closed.

- [ ] **Step 1: Generate-instrumented build**

```bash
cmake -S benchmarks -B benchmarks/build-pgo-gen \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-fprofile-generate=/tmp/pgo_data"
cmake --build benchmarks/build-pgo-gen -j
```

- [ ] **Step 2: Run instrumented binary on the intermediate corpus**

```bash
build-pgo-gen/cpp-luindex/cpp_luindex \
    --linedoc dacapo-23.11-MR2-chopin/dat/luindex/enwiki-abydos-copleston.md \
    --output /tmp/pgo_idx -n 3
llvm-profdata merge -output=/tmp/pgo_data/default.profdata /tmp/pgo_data/*.profraw
```

- [ ] **Step 3: PGO-use build**

```bash
cmake -S benchmarks -B benchmarks/build-pgo-use \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-fprofile-use=/tmp/pgo_data/default.profdata"
cmake --build benchmarks/build-pgo-use -j
```

- [ ] **Step 4: Re-measure, document**

- [ ] **Step 5: Commit**

---

# Tier C — Methodology & validation (Tasks 10–11)

## Task 10: Default-size validation run

**Files:**
- Create: `cpp-luindex/PERF_DEFAULT_RESULTS.md`

**Why:** All Tier A+B work is justified only if it scales. Run the perf harness on `default` (the actual DaCapo benchmark size) and pin the numbers.

- [ ] **Step 1: Wall-clock the default-size run on Release + Tier B optimizations**

```bash
time ./cpp-luindex/perf_harness/run_index_bench.sh default 0 1 | tee /tmp/perf_default.tsv
```

`0 1` = no warmup, single iteration (default-size warmup is too expensive).

- [ ] **Step 2: Validate the cpp index with Java CheckIndex**

```bash
java -cp dacapo-23.11-MR2-chopin/jar/lib/lucene/lucene-core-9.7.0-SNAPSHOT.jar:dacapo-23.11-MR2-chopin/jar/lib/lucene/lucene-backward-codecs-9.7.0-SNAPSHOT.jar \
    org.apache.lucene.index.CheckIndex /tmp/bench_cpp_default_0 2>&1 | tee /tmp/checkindex_default.log
```

Expected: all checks PASS.

- [ ] **Step 3: Run cpp-lusearch against the default-size cpp index**

```bash
mkdir -p /tmp/p9_default_search
./cpp-lusearch/cpp_lusearch -i /tmp/bench_cpp_default_0 \
    --queries c-lusearch/data/queries --field contents \
    -q 2048 -t 1 -o /tmp/p9_default_search
```

- [ ] **Step 4: Write `cpp-luindex/PERF_DEFAULT_RESULTS.md`**

Capture: wallclock, index size, segment count, peak RSS (use `/usr/bin/time -l` on macOS), per-component breakdown (samply / Instruments / DTrace).

- [ ] **Step 5: Commit**

---

## Task 11: PERF_FAIRNESS.md — the methodology doc

**Files:**
- Create: `cpp-luindex/PERF_FAIRNESS.md`

**Why:** The thesis lives or dies on what the numbers mean. Write down explicitly what is and isn't held constant in the comparison.

- [ ] **Step 1: Write `PERF_FAIRNESS.md`**

Sections:

1. **What is being compared.** "Java + GC" vs "C++ + malloc/free" implementations of the DaCapo luindex workload. Not the original Hertz & Berger 2005 design (modified-JVM-with-malloc); a re-implementation comparison.
2. **What is held constant.** Lucene 9.7.0 on-disk format. StandardAnalyzer tokenization. BM25 scoring. NoMergePolicy. Single-threaded indexing. Both -O3 (cpp) / steady-state JIT (Java w/ DaCapo-style warmup). Same input corpus.
3. **What is NOT held constant.** Memory management (the variable of interest). Implementation language (a confound). HotSpot JIT vs AOT (a confound).
4. **Measured deltas.** Reference PERF_BASELINE.md and PERF_DEFAULT_RESULTS.md numbers.
5. **Interpretation.** What % of the gap is honest GC-vs-malloc, what % is JIT-vs-AOT (estimated from cpp-with-shared_ptr vs cpp-with-unique_ptr Δ, which is "atomic refcounting overhead = a known C++ idiom tax that GC doesn't have"). Be honest: if the residual is 2-3× and most is "C++ idiom transliteration tax," say so.
6. **What this comparison cannot claim.** It can't claim that explicit memory management is faster than GC in general — only that this specific cpp implementation against this specific Java reference at these matched configurations shows X% delta.
7. **Future work.** TieredMergePolicy in cpp. Parallel DWPTs. arena-per-thread. Or: rebuild the original Hertz & Berger methodology (modify-JVM-with-malloc) so the implementation language is held constant.

- [ ] **Step 2: Commit**

```bash
git add cpp-luindex/PERF_FAIRNESS.md cpp-luindex/PERF_DEFAULT_RESULTS.md
git commit -m "docs: cpp-luindex perf fairness methodology + default-size results (T7+T8, fair-perf)"
```

---

## Self-Review

**Spec coverage (per the conversation):**
- Build flags (Debug → Release + LTO) — Task 1.
- Measurement infrastructure — Tasks 2, 3.
- Idiom-level wins (BytesRef arena, shared_ptr atomics) — Tasks 4, 5.
- Algorithmic fairness levers — Task 6 (Java side; cpp-side TieredMergePolicy/parallel DWPT explicitly deferred).
- Default-size validation — Task 7.
- Methodology / "what's fair" — Task 8.

**Placeholder scan:** No `<TBD>`, `// TODO`, "implement later," or `<X>` left. The Tier C `<fill>` cells in `PERF_BASELINE.md` (Task 2 Step 4) and `PERF_DEFAULT_RESULTS.md` (Task 7 Step 4) are intentional — they're empty cells in measurement tables that the engineer fills with the harness output. That's a measurement deliverable, not a placeholder in the plan.

**Type / API consistency:**
- `BytesArena::allocate / reserve / concat` defined in T4 are referenced by the FST/BlockTree wiring in T4 step 6 and the `unique_ptr` refactor in T5 ✓.
- `BytesRef::data()` (new in T4) is the only API change observers need; existing comparison ops keep working ✓.
- `iterations` in T3 step 1 reuses the existing variable already declared in `cpp-luindex/main.cpp` (per its `usage()` text) ✓.
- The `--merging` flag in T6 step 2 is consumed only by the perf harness (T2 Step 1's `tool=java` branch passes nothing extra; T6 just adds opt-in behavior). Default = NoMergePolicy. Match.

**Gates:**
- Phase 9 four-way bit-exact equivalence is rerun after EVERY Tier B task (T4 Step 7, T5 Step 5). Any regression there means the optimization changed semantics and must be reverted before continuing.
- Perf harness numbers are the regression gate every later task moves; PERF_BASELINE.md is the source of truth.

**What this plan does NOT do (intentionally):**
- TieredMergePolicy in cpp (~weeks of work; T6 holds Java structurally constant instead).
- Parallel `DocumentsWriterPerThread` in cpp (same).
- The deferred T8.5 IndexWriter "next-generation segment counter" bug — irrelevant to one-shot index-then-search workload.
- Re-implementing Hertz & Berger's modified-JVM methodology — that's a different thesis project; surfaced in PERF_FAIRNESS.md as future work.

If the post-T6 gap is already <4×, ship without T7/T8 idiom additional work and just write PERF_FAIRNESS.md. If post-T6 gap is still 5-10×, T7 default-size measurement + the per-component flame graph in PERF_DEFAULT_RESULTS.md tells the engineer where the residual is and informs whether to invest in the deferred algorithmic work.
