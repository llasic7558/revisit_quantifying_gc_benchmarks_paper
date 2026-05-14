# C Benchmark Allocation Fidelity — Design

**Date:** 2026-04-18
**Status:** Design — awaiting implementation plan
**Scope:** 8 of the 10 C benchmarks (skip c-avrora, c-fop — both Phase-1 skeletons)

## Problem

The C benchmark suite is the primary experimental methodology for comparing explicit memory management (malloc/free) against Java GC. For the comparison to be valid, each C benchmark must exercise malloc/free at a rate proportional to what the corresponding Java DaCapo benchmark actually puts on the heap.

Empirical measurement at `-s default -n 1` (via JFR `ThreadAllocationStatistics` on the Java side and `--alloc-stats` on the C side) shows the suite is out of calibration:

| Benchmark | C bytes | Java bytes | Ratio | Classification |
|---|---|---|---|---|
| c-sunflow | 1,843 MB | 78.5 MB | 23.5× over | Bad |
| c-luindex | 969 MB | 1,654 MB | 0.59× low | Good-ish |
| c-lusearch | 121 MB | 189 MB | 0.64× low | Concerning |

c-sunflow's overshoot is caused by `V3/RTCH/HTCH` "touch" macros in `sunflow.h` that heap-allocate every `Vec3`, `Ray`, and `HitRecord` to match Java's source-level `new`. This design assumed the Java program actually heap-allocates those objects; measurement shows HotSpot's escape analysis eliminates most of them, so C pays malloc cost for work that is free on the Java side.

c-lusearch has the opposite problem: per-query allocation pressure is below Java's (Java JFR shows per-query `SegmentTermsEnumFrame`, `ByteArrayDataInput`, `ScoreDoc` churn that has no C analog), plus a stats-ordering bug that makes the leak appear worse than it is.

The remaining 5 in-scope benchmarks (c-graphchi, c-h2, c-pmd, c-xalan, c-zxing) have not yet been measured at `-s default`; their fidelity status is unknown.

## Methodology decision

**Approach chosen:** Match Java's *runtime* heap-allocation footprint. The C-side malloc/free rate should mirror what actually reaches the GC heap under modern optimized Java (Corretto 25 HotSpot), not the source-level `new` count.

Two approaches were rejected:

- **Aggregate-bytes matching** (tune C to hit the same total MB, no per-class correspondence) — coarse; allows C to hit the right total by allocating unrelated junk.
- **Disable JIT/escape analysis on the Java side and match that** (framed earlier as "Hertz-Berger style") — rejected after verifying the paper does not use `-Xint` and does not mention escape analysis. Hertz & Berger 2005 used Jikes RVM in its optimized "fast" configuration. The `-Xint` framing was incorrect.

The chosen approach gives a fair modern-Java comparison and is consistent with how the C benchmarks are meant to be used alongside current HotSpot measurements.

## Scope

**In scope (8):** c-graphchi, c-h2, c-luindex, c-lusearch, c-pmd, c-sunflow, c-xalan, c-zxing.

**Skipped (2):** c-avrora (Phase 1 scaffolding, single-mote ELF load only), c-fop (explicitly "Phase 1 skeleton" in source, `--input FILE` only, no DaCapo harness mode). Both will be flagged `allocation_fidelity: skip` in `benchmarks.yaml` with an inline reason.

## Measurement methodology

### Java-side

**`perf_harness/alloc_fidelity.jfc`** (new) — JFR config enabling `jdk.ObjectAllocationInNewTLAB` and `jdk.ObjectAllocationOutsideTLAB` at full fidelity, stack traces on, other event categories off.

**`perf_harness/measure_java_allocations.py`** (new) — invoked as `measure_java_allocations.py <benchmark> [--size default] [--iterations 1] [--force]`. Runs DaCapo with the custom JFR profile, post-processes the recording with `jfr print`, and aggregates to a JSON baseline:

```json
{
  "benchmark": "sunflow",
  "size": "default",
  "iterations": 1,
  "total_bytes": 82301950,
  "top_classes": [
    { "class": "org.sunflow.core.Ray", "count": 6094, "bytes": 389968 }
  ],
  "size_buckets": { "0-16": 12345, "...": "..." }
}
```

Caches both JFR and JSON under `perf_harness/baselines/java_allocations/<benchmark>_<size>.{jfr,json}`. Re-run only with `--force` or when JSON is missing.

**Benchmark-window accounting:** the script extracts allocations only between the DaCapo `starting` and `PASSED` markers, by timestamp-filtering events. This strips JVM startup, classloading, and JIT-compile noise — which matters a lot for c-luindex (currently at 1,654 MB cumulative; benchmark-window alone is likely far smaller).

### C-side

**`benchmarks/common/alloc_track.{h,c}`** (new, replaces per-benchmark copies) — shared allocation-tracking library.

New macro: `TRACKED_MALLOC_AT(site_name, sz)` — takes a static string naming the allocation site (e.g. `"Ray"`, `"TopNCollector"`, `"DomElement"`). Internally keyed by interned string pointer (identity compare, no hashing in hot path). On exit or `--alloc-stats`, emits a per-site breakdown.

Existing `TRACKED_MALLOC(sz)` stays as a wrapper that records to a `"<unknown>"` bucket, so legacy call sites keep working. Each benchmark migrates call sites incrementally as part of its fix phase.

Per-site output:

```
Per-site allocation:
  Ray           :  6120 allocs,   391 KB
  Color         :   314 allocs,    15 KB
  <unknown>     : 12 allocs,      288 B
```

### Comparator

**`perf_harness/compare_allocations.py`** (new) — reads the Java baseline JSON and the C `--alloc-stats --json` output, produces a FIDELITY.md-ready table with total-bytes ratio, per-site pairing, and pass/fail against ±25%. Per-benchmark `alloc_fidelity_map.yaml` declares the Java-class → C-site mapping for the top-5 hotspots; the comparator fails loudly if a mapping is missing.

### Acceptance criteria (per benchmark)

1. **Functional gate** — existing `make test-fidelity` digest/output comparison still passes.
2. **Balance gate** — `abs(malloc_count - free_count) / malloc_count < 0.01`.
3. **Allocation-fidelity gate** — C total bytes within ±25% of Java benchmark-window bytes at `-s default -n 1`, and top-5 C sites map to Java's top-5 by workload semantics.

## Per-benchmark diagnosis + fix plan

### Already measured at `-s default`

**c-sunflow** — 1,843 MB (23.5× over). Strip `V3`, `RTCH`, `HTCH` macros and the `SUNFLOW_STACK_ALLOC` conditional from `sunflow.h`. Rewrite `render.c` call sites using stack locals for `Vec3`/`Ray`/`HitRecord` (they were stack anyway; just drop the wrappers). Re-add **targeted** `TRACKED_MALLOC_AT` only at sites where Java JFR shows actual heap churn: `Ray`, `Color`, `LightSample`, `ShadingState`, `ImageSample`, per-row `double[]`/`byte[]`. Target: C total within ±25% of ~78 MB (~60–100 MB).

**c-luindex** — 969 MB (0.59× low). First re-measure Java with benchmark-window-only accounting; likely the 1,654 MB figure is inflated by JVM startup and compile. If the benchmark window is ≤1,200 MB, c-luindex is already in-spec and no code change is needed. If still above, add targeted `byte[]`/`int[]` scratch churn to match. Expected outcome: no-op or minor.

**c-lusearch** — 121 MB (0.64× low), plus two pathologies. Three sub-fixes:
- **2a.** Move the `--alloc-stats` print at `lusearch.c:273` to after `query_sets_free` + `index_free_search` at lines 315–316. Free count should jump from ~1.5M to match the ~3M malloc count.
- **2b.** Audit the residual ~500k unpaired per-query mallocs surfaced after 2a. Pair or eliminate.
- **2c.** Add per-query `TRACKED_MALLOC_AT`/`TRACKED_FREE` pairs for `SegmentTermsEnumFrame`, `ByteArrayDataInput`, `ScoreDoc`, per-query `float[]`/`long[]` — sized to match JFR per-class bytes.

### Not yet measured (Phase 0 discovers their state)

**c-graphchi**, **c-h2**, **c-pmd**, **c-xalan**, **c-zxing** — no default-size measurement on record. Default-size baselines come out of Phase 0. Any that land outside ±25% after Phase 0 get minor tuning in Phase 3. Expected: most are no-ops (small, h2, pmd, xalan, zxing all looked balanced in small-size static audit).

c-graphchi preliminary small-size measurement: 97,210 mallocs = 97,210 frees, 83.8 MB, 436 KB peak. Clean pairing; unknown how it scales to default.

## Shared scaffolding

**`benchmarks/common/alloc_track.h`** — header with macros and per-site hashmap. Thread-safe via atomic counters + per-site lock-free write-once slots (site names are static strings, so pointer identity is stable).

**`benchmarks/common/alloc_track.c`** — counter definitions, per-site dump routine.

Each benchmark's existing `alloc_track.c` is deleted; its `#include`s switch to the common header. The `TRACKED_MALLOC`/`TRACKED_FREE` macros keep the same names and behavior; only `TRACKED_MALLOC_AT` is new.

Build integration: update each benchmark's `Makefile` and `CMakeLists.txt` to point at `../common/alloc_track.c`. The existing per-benchmark CMake rules already compile `alloc_track.c` as a TU — they just need the path updated.

## Execution phases

- **Phase 0 — Scaffolding + baseline.** Build `common/alloc_track.{h,c}`, `alloc_fidelity.jfc`, `measure_java_allocations.py`, `compare_allocations.py`. Pilot the shared header on c-luindex (closest to in-spec, so any regression is obvious). Measure all 8 benchmarks at `-s default -n 1`. Commit baselines + `docs/benchmark-alloc-fidelity.md` scorecard.
- **Phase 1 — c-sunflow.** Strip touch-macros, rewrite `render.c`, re-add targeted site-level churn. Re-measure.
- **Phase 2 — c-lusearch.** Three sub-commits: 2a stats ordering, 2b unpaired audit, 2c per-query churn. Re-measure after each.
- **Phase 3 — Small tuning** for any of c-graphchi/c-h2/c-luindex/c-pmd/c-xalan/c-zxing whose Phase-0 numbers land outside ±25%. Expected to be mostly no-ops.
- **Phase 4 — Suite-wide gate.** Wire `compare_allocations.py` into `make test-fidelity`. Flag c-avrora and c-fop `allocation_fidelity: skip` in `benchmarks.yaml`. Re-run full sweep. Commit final scorecard + per-benchmark FIDELITY.md updates.

**Rough effort:** ~3–5 days total. Phase 1 (c-sunflow) and Phase 2 (c-lusearch) are the two real engineering phases. Phase 0 is measurement scripting; Phases 3–4 are cleanup.

## Testing

**Scaffolding tests** (pytest under `perf_harness/tests/`):
- `test_alloc_track.c` (new) — allocate at 3 sites, verify per-site counts; thread-safety test with 2 pthreads; edge cases (`NULL` free, zero-size malloc).
- `test_measure_java_allocations.py` (new) — run against a minimal Java fixture with known allocation count; assert JSON output correctness within 5%.
- `test_compare_allocations.py` (new) — hand-written Java and C JSONs, assert pass/fail boundary at ±25%, assert missing-mapping fails loudly.

**Per-benchmark validation:** each Phase 1/2/3 change passes all three gates (functional, balance, allocation-fidelity). Pre-fix and post-fix numbers recorded in that benchmark's `FIDELITY.md` so the delta is auditable.

**Suite-wide validation:** `make test-fidelity` runs all 4 gates (existing digest/output, plus new allocation-fidelity) for all 8 benchmarks. Full sweep on macOS dev host is acceptance-sufficient — Linux bare-metal perf runs (separate, user-driven) don't need to rerun fidelity since it's platform-independent.

## Risks / open questions

- **Full-fidelity JFR recordings may be large and slow.** c-luindex at default allocates >1 GB; `ObjectAllocationInNewTLAB` captures every TLAB replenishment. Mitigation: if file size or runtime overhead is prohibitive, use `ThreadAllocationStatistics` for the total-bytes gate and only run full-fidelity recording at `-s small` to identify top-N classes. Decide after first Phase-0 run.
- **ScoreDoc has no per-query lifetime in c-lusearch** — it lives inside the `TopNCollector` heap for the duration of the query, then is recycled. Adding `_touch`-style churn may need per-heap-operation granularity rather than per-query. Resolved inside Phase 2c.
- **`SUNFLOW_STACK_ALLOC` conditional removal risk.** Before deletion, grep the repo and recent plans for dependents. If downstream code relies on stack-only mode, keep the conditional but flip the default.
- **c-h2 and c-xalan may already be in spec.** Phase 0 may close Phase 3 for those before it starts; that's fine.

## Done condition

The spec is implemented when:
- All 8 in-scope benchmarks' scorecard rows show `in_spec` at `-s default -n 1`.
- `make test-fidelity` passes functional, balance, and allocation-fidelity gates for all 8.
- `docs/benchmark-alloc-fidelity.md` scorecard is committed, regenerated by the comparator.
- Each in-scope benchmark has an updated `FIDELITY.md` with the top-5 site pairing table and pre-/post-fix numbers.
- c-avrora and c-fop are marked `allocation_fidelity: skip` in `benchmarks.yaml` with an inline reason.
