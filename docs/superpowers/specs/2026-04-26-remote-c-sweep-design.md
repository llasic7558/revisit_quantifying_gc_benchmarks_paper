# Remote C-vs-Java Sweep — Phase 1 Design

**Status:** Draft
**Date:** 2026-04-26
**Branch:** `feat/c-fop`
**Target host:** `54.175.13.237` (replaces prior `c6g.metal@3.92.188.172`)

## 1. Purpose

Run a preview Hertz & Berger-style sweep on the new bare-metal Linux host that
adds two new axes to the existing `perf_harness` matrix:

- **Optimization-level ladder** for C ports: `-O0, -O1, -O2, -O3`.
- **AddressSanitizer** in two roles: a correctness pass (pass/fail) and a
  perf-axis variant alongside the allocators.

The sweep also re-baselines the two Java benchmarks whose code/workload changed
since the last run (`xalan`, `h2`) and reuses cached results for the other five
unchanged Java benchmarks.

This is **Phase 1**: 1 core, `default` size, 3 trials. Phases 2/3 (core counts
2, 4, 8) are out of scope for this design but supported by the same harness
without code changes.

## 2. Architecture

```
local (macOS, feat/c-fop)
  └── git push feat/c-fop
        └── remote 54.175.13.237 (Linux bare-metal)
              ├── git pull + scripts/build_all_variants.sh
              │     ↳ builds opt × allocator × asan binaries (~119 total)
              ├── perf_harness/run_harness.py
              │     (new --opt-levels, --with-asan, --asan-correctness-only)
              │     ├── C perf:  7 ports × 4 opts × 4 build-flavors × 3 trials
              │     ├── Java:    {xalan, h2} × 4 GCs × heap-sweep × 3 trials
              │     └── ASan correctness: 7 ports × 1 run @ -O1 -fsanitize=address
              ├── perf_harness/aggregate.py    (unchanged)
              └── perf_harness/plots.py        (4 new + 2 enhanced plot generators)
```

The harness's existing primitives (`perf stat` wrapping, `taskset` pinning, RSS
poller, median+MAD aggregator, JSONL ground truth) are reused as is. The new
work is purely additive: new YAML keys, new CLI flags, new plots, no behavior
change when the new flags are absent.

## 3. Sweep matrix (Phase 1)

### 3.1 C perf

```
4 opts (O0..O3) × 4 build flavors (glibc, mimalloc, jemalloc, asan) × 3 trials
  = 48 cells per benchmark per size
× 7 benchmarks (luindex, lusearch, sunflow, xalan, h2, zxing, pmd)
× 1 size (default)
× 1 core
= 336 C perf runs
```

Trial 0 is dropped (harness default). Effective measured runs = 224.

### 3.2 ASan correctness pass

```
7 benchmarks × 1 run × -O1 -fsanitize=address × default size
= 7 runs
```

Pass/fail only. ASan crashes/leaks/UAF land in `failures.log`; no perf counters
collected. Run **before** the perf sweep so a memory bug in any C port is caught
before we burn machine hours.

### 3.3 Java perf

Re-baseline the two changed benchmarks only:

```
2 benchmarks (xalan, h2) × 4 GCs (g1, parallel, zgc, serial) × heap_sweep × 3 trials
```

`heap_sweep_multipliers = [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]` of the
benchmark's minheap, where minheap is **freshly re-discovered** for both
xalan and h2 because their workload changed since the cached values were
measured. The other five Java benchmarks are not rerun; their cached results
are merged in at plot time only.

### 3.4 cpp ports (additive)

Existing `benchmarks.yaml` entries `lusearch-cpp`, `biojava-cpp-a1`,
`biojava-cpp-a3` already declare `allocator_variants: [glibc, mimalloc,
jemalloc]`. Phase 1 includes them in the sweep at their **current** build
flavors only — no new opt-level cross for cpp. The build orchestrator runs
their existing allocator-variant make/cmake commands; resync ensures the
remote has the latest source.

### 3.5 Out of scope for Phase 1

- Core counts 2, 4, 8 (Phase 2/3).
- `small` and `large` sizes.
- New allocators beyond glibc/mimalloc/jemalloc.
- Java reruns for the five unchanged benchmarks (results + minheap cached on
  remote; verified by `git rev-parse HEAD` inside the prior bundle's
  `run_info.txt` matching what the cached data was measured against).
- Opt-level sweep for cpp ports.

## 4. Code changes

| File | Change |
|---|---|
| `perf_harness/benchmarks.yaml` | Add per-benchmark `c.opt_levels: [O0, O1, O2, O3]` and `c.asan: true`. |
| `perf_harness/registry.py` | Parse the two new fields. |
| `perf_harness/command_builder.py` | Binary-name convention extended to `<bench>_<opt>_<alloc>` and `<bench>_<opt>_asan`. Build the cartesian set; skip cells where the binary is missing (existing pattern). |
| `perf_harness/run_harness.py` | New flags `--opt-levels O0,O1,O2,O3`, `--with-asan` (perf-axis), `--asan-correctness-only`. Default behavior unchanged when flags are absent. |
| `perf_harness/plots.py` | Three new plot generators (see §6). Pure functions over `raw.jsonl`. |
| `c-*/Makefile` (each port) | Add `make opt-variants` target that builds `<bench>_O{0,1,2,3}_{glibc,mimalloc,jemalloc}` and the ASan binaries. Re-uses existing `make allocator-variants` plumbing. |
| `scripts/build_all_variants.sh` | New: idempotent build orchestrator that invokes `make opt-variants` per benchmark and reports a missing-binary table at the end. |

`c-xalan/` and `c-h2/` source code is **not** edited — they just rebuild on the
remote with the new variants.

### 4.1 Build matrix per benchmark

```
4 opts × 3 allocators           = 12 perf binaries
4 opts × 1 asan flavor          = 4 perf binaries
1 dedicated asan-correctness    = 1 binary  (-O1 -fsanitize=address -g)
                                  ─────────
                                  17 binaries × 7 benchmarks = ~119 total
```

Each binary is small; the long pole is the ICU/Lucene-heavy ports. Whole build
should complete in well under an hour wall-clock on the remote.

## 5. Results layout (per-experiment separation)

```
perf_harness/results/2026-04-26-phase1/
  ├── c-perf/
  │     ├── raw.jsonl
  │     ├── summary.csv
  │     ├── failures.log
  │     ├── plots/
  │     └── run_info.txt
  ├── asan-correctness/
  │     ├── raw.jsonl          (status only, no perf counters)
  │     ├── failures.log
  │     └── run_info.txt
  └── java-xalan-h2/
        ├── raw.jsonl
        ├── summary.csv
        ├── failures.log
        ├── plots/
        └── run_info.txt

perf_harness/results/<prior-bundle>/   (read-only, existing on remote)
```

Each subdir is a self-contained bundle. `aggregate.py` and `plots.py` accept
either a single bundle or a list, so cross-experiment plots (allocator
deep-dive, heap-sweep with C reference band) can pull from the new C bundle and
the cached Java bundle simultaneously without copying data.

## 6. Plotting

All plots are pure functions of one or more `raw.jsonl` bundles.

1. **Execution-time headline** (`exec_time_by_opt.png`, one PNG per benchmark)
   X = opt level (`O0..O3`); Y = median `wall_seconds` with MAD bars; one bar
   group per build flavor (glibc, mimalloc, jemalloc, asan-perf).

2. **Allocator deep-dive** (`allocator_deepdive.png`, one composite figure)
   2 columns × 7 rows (one row per benchmark). Left: median `wall_seconds`
   for {glibc, mimalloc, jemalloc} at `-O2`. Right: same at `-O3`. Plus a
   per-benchmark delta panel rendering `(mimalloc − glibc) / glibc` and
   `(jemalloc − glibc) / glibc` as percent, so allocator wins/losses are
   readable directly.

3. **ASan-overhead overlay** (`asan_overhead.png`)
   Per (benchmark, opt level), overlay ASan-perf as a transparent bar on top of
   glibc; the visible delta is the ASan overhead multiplier.

4. **Heap-sweep curves — wall time** (`heap_sweep.png` and
   `heap_sweep_normalized.png`, one each per Java benchmark)
   X = heap size as multiple of minheap (1.0× through 6.0×); Y = median
   `wall_seconds` (raw) or `wall_seconds / c-glibc` (normalized); one line per
   GC ∈ {G1, Parallel, ZGC, Serial}. Adds a horizontal C reference band
   (median across {glibc, mimalloc, jemalloc} at `-O2`, default size, same
   benchmark). Five of the seven benchmarks read Java data from the cached
   bundle; xalan and h2 read from the fresh `java-xalan-h2/` bundle.
   *Status: `heap_sweep.png` and `heap_sweep_normalized.png` already exist in
   `plots.py` today; only the multi-bundle source plumbing is new.*

5. **Heap-sweep curves — Hertz & Berger normalized**
   (`heap_sweep_dacapo_normalized.png`, one per Java benchmark)
   The faithful H&B chart. X = heap size / minheap; Y = median
   `dacapo_iter_seconds / c-glibc.wall_seconds`. Uses DaCapo's reported
   iteration time so JVM startup, class loading, and JIT warmup are excluded
   from the GC-overhead axis — only the *measured iteration* counts.
   `aggregate.py` already extracts `dacapo_iter_seconds`; this generator is
   new. Same multi-bundle plumbing as item 4.

6. **Existing plots retained:** per-metric bars from `summary.csv` and
   RSS-over-time line plots, unchanged.

## 7. Sync plan (local → remote)

```
local                              remote 54.175.13.237
─────                              ─────────────────────
git push origin feat/c-fop  ──→    git fetch && git checkout feat/c-fop && git pull
                                     │
                                     ├── ./install_deps.sh --check
                                     ├── ./install_deps.sh --mimalloc --jemalloc  (if missing)
                                     ├── scripts/build_all_variants.sh
                                     ├── kernel.perf_event_paranoid=1
                                     └── verify ~119 binaries present
```

Git is the source of truth; no rsync, no tarball. The build orchestrator is
idempotent so re-runs are cheap.

## 8. Phasing

**Phase 1 (this design):**

1. Land code changes from §4 on `feat/c-fop`.
2. Push branch; pull on remote.
3. Run `scripts/build_all_variants.sh`.
4. Run ASan correctness pass (fail fast on any memory bug).
5. Run C perf sweep (336 cells).
6. Run Java sweep for xalan + h2 (re-discover minheap, then heap-sweep × 4 GCs × 3 trials).
7. Aggregate + plot, merging the cached Java bundle for the other five benchmarks.

**Phase 2/3 (later, no code changes):** rerun the same matrix with `--cpu`
widened to 2, 4, 8 cores.

## 9. Acceptance criteria

- All ~119 binaries built without warning regressions.
- ASan correctness pass: 0 errors across 7 benchmarks at `default` size.
- `c-perf/` bundle: 336/336 cells populated (documented skips allowed; logged).
- `java-xalan-h2/` bundle: heap-sweep curves for both benchmarks complete
  across 4 GCs and 3 trials each, with re-discovered minheap recorded.
- All six plot families (§6 items 1–6) render from a single
  `python3 -m perf_harness.plots <c-perf> --sources <c-perf> <java-xalan-h2> <prior-bundle>`
  invocation. In particular, every Java benchmark gets its
  `heap_sweep_dacapo_normalized.png` (the H&B-faithful chart).
- `run_info.txt` in each bundle records: kernel, CPU model, JDK version, git
  SHA (`feat/c-fop` HEAD) plus exact CLI args.

## 10. Risks and mitigations

- **Mimalloc/jemalloc missing on remote.** `install_deps.sh --check` runs
  before build; failures abort early.
- **`-O3` miscompiles a port.** Caught by the harness's existing equivalence
  tests (`pytest c-*/test_*_equivalence.py`) which the build orchestrator runs
  per port after building. Failing port skips its `-O3` cells with a logged
  reason.
- **ASan finds a real bug.** Sweep stops at step 4 of Phase 1 and the
  correctness pass output is the deliverable until the bug is fixed.
- **Re-discovered minheap differs sharply from cached value.** Logged in
  `run_info.txt`; the heap-sweep curve still works since multipliers are
  relative to the freshly measured minheap.
- **Cached Java bundle and new remote may have different CPU architectures.**
  The prior cached bundle was measured on `c6g.metal` (ARM Graviton). The new
  remote at `54.175.13.237` has not yet been queried for architecture. The
  build orchestrator runs `lscpu` and writes the result into every bundle's
  `run_info.txt`. If `plots.py` finds the cached Java bundle's CPU vendor
  doesn't match the new C bundle's, it refuses to render the heap-sweep plot
  for the affected benchmarks and emits a clear error pointing at the
  mismatch. **Mitigation if architectures mismatch:** either (a) re-run the
  five unchanged Java benchmarks on the new host (Phase 1.5, ~hours), or
  (b) restrict Phase 1 plots to xalan + h2 + all 7 C ports and defer the
  full C-vs-Java overlay to a host-consistent rerun. Pick at runtime once
  `lscpu` output is in hand.
