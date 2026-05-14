# Allocation Fidelity Validation — Design

**Date:** 2026-04-22
**Status:** Design (pending user review)
**Motivation:** The C ports pass output-equivalence tests, but LOC gaps (~1–2K
lines each vs Java library stacks of hundreds of thousands) raise a legitimate
question about whether they exert *equivalent allocator pressure* — the thing a
GC-vs-malloc replication actually measures. This spec defines a reproducible
validation that answers that question with ratios, not hand-waves.

## Goal

Produce a per-benchmark "allocation pressure ratio" row for each in-scope C
port, validating that it allocates at a rate and shape comparable to its Java
DaCapo counterpart. Output lives in `docs/benchmark-fidelity-scorecard.md` and
per-benchmark `FIDELITY.md` files, backed by JFR and `-Xlog:gc*` captures
committed as JSON summaries so a reader can re-run them.

This validation answers: *"Is the memory-management work being compared actually
the same memory-management work, or is the C port allocating dramatically less
than Java and getting credit for it?"*

## Non-Goals

- Not a CI gate. Runs on demand; numbers are frozen into the scorecard.
- Not a lifetime-distribution study. Young-gen survival rate, promotion rate,
  and residency curves over time are out of scope. Possible follow-up if a
  surprise surfaces.
- Not a re-timing study. Timing numbers in the existing scorecard are
  independent of this work and remain authoritative.
- Not coverage for c-h2, c-pmd (already excluded from the harness), c-avrora,
  or c-fop (never completed as ports).

## Scope

### Deep-dives (exact allocation capture)

- `c-xalan` — the 60× RSS gap vs Java is the single largest suspected fidelity
  anomaly in the study.
- `c-lusearch` — allocation-heavy workload (2.2M allocs / 514 ms at default),
  where GC vs malloc pressure matters most.
- `c-luindex` — Java is 1.8× faster than C here; need to confirm allocation
  pressure is matched before attributing the gap to JIT.

### Sanity checks (aggregate byte capture)

- `c-sunflow`, `c-graphchi`, `c-biojava`, `c-zxing` — one number each, enough
  to flag surprises without blowing up the work.

### Single input size

Default size only. Rationale: the thesis perf numbers are reported at default;
the allocation ratios should be at the same size. Running JFR with `-XX:-UseTLAB`
at default is slow but tolerable (~15–45 min total across the three deep-dives).
Small-size validation would not transfer cleanly to default-size claims.

## Architecture

Two Python tools in `perf_harness/`, plus a results directory and a committed
JFC configuration file.

```
perf_harness/
  java_alloc_profile.py       # Captures Java allocation data for one benchmark
                              # Modes: --mode=exact | --mode=aggregate
                              # Writes: results_alloc_fidelity/<bench>_<size>_java.json
                              # Archives raw .jfr / gc.log alongside JSON

  alloc_fidelity_report.py    # Generates ratio table from Java + C JSON summaries
                              # Writes scorecard section + per-benchmark FIDELITY.md blocks

  alloc-capture.jfc           # Custom JFR preset: profile.jfc + throttle disabled
                              # on jdk.ObjectAllocationOutsideTLAB

results_alloc_fidelity/       # JSON committed; raw .jfr/.gc.log gitignored
  c-xalan_default_java.json
  c-xalan_default_c.json
  ...
```

C-side input is the existing `--alloc-stats` text output. A small parser in
`alloc_fidelity_report.py` normalizes it into the same JSON shape as the Java
summary — no changes to the C benchmarks themselves.

### Why split capture and reporting?

Capture runs on the Linux measurement host (c6g.metal) over SSH; reporting can
run anywhere. Splitting lets the reporting step iterate locally without
re-running Java. The two scripts share a JSON schema, nothing else.

### Why parse `--alloc-stats` text instead of adding `--alloc-stats-json`?

Smaller blast radius. The C benchmarks are stable; adding a flag across seven
directories for one consumer is not worth it. If a second consumer ever needs
structured alloc stats, revisit.

## Data Capture

### Deep-dive capture (JFR, exact counts)

```bash
java \
  -XX:-UseTLAB \
  -XX:+UnlockDiagnosticVMOptions \
  -XX:StartFlightRecording=settings=perf_harness/alloc-capture.jfc,filename=<bench>_default.jfr \
  -XX:FlightRecorderOptions=stackdepth=64 \
  -Xlog:gc*:file=<bench>_default.gc.log \
  -jar dacapo-23.11-MR2-chopin.jar -s default -n 1 --no-validation <bench>
```

- `-XX:-UseTLAB` forces every heap allocation through the slow path, firing
  `jdk.ObjectAllocationOutsideTLAB` exactly once per allocation. Without this,
  JFR allocation events are sampled per-TLAB-refill, not per-object.
- `alloc-capture.jfc` is a copy of the standard `profile.jfc` with the
  `jdk.ObjectAllocationOutsideTLAB#threshold=0ms` and `#enabled=true`
  overrides applied, and the rate throttle removed. Committed so runs are
  reproducible.
- JIT stays enabled (no `-Xint`). The perf runs measure JIT-optimized
  execution; escape-analyzed allocations are eliminated there too, so counts
  should match reality.
- `-Xlog:gc*` also captured for cross-validation (see Sanity Gates below).

Parse via `jfr print --json --events jdk.ObjectAllocationOutsideTLAB,jdk.GCHeapSummary <file>`
and aggregate. Output JSON:

```json
{
  "benchmark": "xalan",
  "size": "default",
  "mode": "exact",
  "host": "c6g.metal",
  "jdk_version": "21.0.x",
  "capture_wall_seconds": 847.2,
  "total_alloc_count": 14328192,
  "total_alloc_bytes": 1247835648,
  "size_histogram": {
    "le_16": 8765432,
    "17_64": 3456789,
    "65_256": 1234567,
    "257_1024": 654321,
    "gt_1024": 217083
  },
  "top_types_by_bytes": [
    {"class": "java.lang.String", "count": 3421567, "bytes": 287654321},
    {"class": "[C", "count": 3421567, "bytes": 198765432}
  ],
  "peak_heap_bytes": 187654321,
  "jfr_gc_bytes_agreement": 1.01,
  "jfr_drop_events": 0
}
```

### Sanity-check capture (aggregate bytes)

```bash
java \
  -Xlog:gc*,gc+heap=info:file=<bench>_default.gc.log:time,level,tags \
  -jar dacapo-23.11-MR2-chopin.jar -s default -n 1 --no-validation <bench>
```

Total bytes allocated =
`sum over GC events of (heap_used_pre_gc - heap_used_post_previous_gc)`
+ `(heap_used_at_exit - heap_used_post_last_gc)`.

Output JSON:

```json
{
  "benchmark": "biojava",
  "size": "default",
  "mode": "aggregate",
  "host": "c6g.metal",
  "jdk_version": "21.0.x",
  "capture_wall_seconds": 24.1,
  "total_alloc_bytes": 412345678,
  "peak_heap_bytes": 178945612,
  "gc_count": 23
}
```

### C-side normalization

```json
{
  "benchmark": "xalan",
  "size": "default",
  "total_alloc_count": 9234567,
  "total_alloc_bytes": 582345678,
  "size_histogram": {"le_16": ..., "17_64": ..., ...},
  "peak_rss_bytes": 3145728
}
```

Peak RSS comes from the existing `perf_harness/rss_poller.py` path (or `ps`
during the capture). Size-histogram buckets must exactly match the Java side
(`le_16`, `17_64`, `65_256`, `257_1024`, `gt_1024`).

## Analysis and Output

### Ratio computation

All ratios are Java / C. Direction matters — Java > C is the expected case
(language-level overhead); C > Java would be surprising and worth explaining.

Classification uses absolute deviation from 1.0, measured as `|log2(ratio)|`:

- `|log2(ratio)| ≤ 1` (0.5×–2×) → **matched**
- `1 < |log2(ratio)| ≤ log2(5)` (2×–5× or 0.2×–0.5×) → **noted**
- `|log2(ratio)| > log2(5)` (>5× or <0.2×) → **flagged**

### Per-row verdict

Each row has three ratio dimensions: count, bytes, RSS. The row verdict is the
worst classification across the three, with a suffix identifying which
dimension was worst (e.g., `noted + RSS flag` if count and bytes are noted but
RSS is flagged). This lets a reader see at a glance that xalan is not broken on
allocation flow — it's broken on residency — which is a different conversation.

### Scorecard table

Added as a new section ("Allocation Pressure Fidelity") in
`docs/benchmark-fidelity-scorecard.md`:

| Benchmark | Mode | C allocs | Java allocs | Count ratio | C bytes | Java bytes | Byte ratio | RSS ratio | Verdict |
|-----------|:----:|---------:|------------:|:-----------:|--------:|-----------:|:---------:|:---------:|:-------:|
| c-xalan | exact | … | … | … | … | … | … | … | … |
| c-lusearch | exact | … | … | … | … | … | … | … | … |
| c-luindex | exact | … | … | … | … | … | … | … | … |
| c-sunflow | aggregate | — | — | — | … | … | … | … | … |
| c-graphchi | aggregate | — | — | — | … | … | … | … | … |
| c-biojava | aggregate | — | — | — | … | … | … | … | … |
| c-zxing | aggregate | — | — | — | … | … | … | … | … |

### Per-benchmark detail block

One section added to each `c-*/FIDELITY.md` under the heading "Allocation
Pressure". Deep-dive benchmarks get the size-distribution table and top-5
Java types. Sanity-check benchmarks get three lines: Java bytes, C bytes,
ratio, verdict.

### Raw artifacts

Committed: JSON summaries in `perf_harness/results_alloc_fidelity/`.

Gitignored (regeneratable from the commands in this document): `.jfr` files
(~50–500 MB each) and `.gc.log` files. A reader who wants to re-verify can
rerun the capture; the committed JSON is enough for ratio verification.

## Sanity Gates

Run by `alloc_fidelity_report.py` before emitting any row:

1. **JFR vs `-Xlog:gc` cross-check.** Deep-dive JFR total bytes must agree
   with the `-Xlog:gc` total-bytes-allocated sum within ±5%. Disagreement
   means either JFR is dropping events (throttle still active, buffer
   overflow) or GC logs are missing an allocation path (NIO direct buffers,
   `Unsafe.allocateMemory`). `jfr_gc_bytes_agreement` field in the JSON
   records the actual ratio; rows with < 0.95 or > 1.05 are marked
   `capture_suspect` and not reported.
2. **JFR drop check.** `jfr summary <file>` must report zero dropped events
   for the allocation event class. If non-zero, the capture is invalid;
   increase JFC `maxsize`/`maxage` and rerun. `jfr_drop_events` field in
   the JSON records the count.
3. **Two-run determinism.** Each deep-dive is captured twice. Byte counts
   must agree within 1% across the two runs. Divergence indicates
   non-deterministic JFR event delivery or non-deterministic benchmark
   behavior; either way, flag until resolved.
4. **C alloc-bytes vs peak-RSS plausibility.** Not a hard gate, but the
   report surfaces `(total_alloc_bytes / peak_rss_bytes)` as a churn
   indicator. A ratio of 100× is plausible (alloc/free/realloc churn); a
   ratio of 0.5× means `--alloc-stats` is likely under-counting.

## Risks

1. **JFR event dropping despite throttle override.** On xalan/lusearch (high
   allocation rates) the JFR buffer may overflow even with `threshold=0ms`.
   Mitigation: set `maxsize=1g,maxage=60m` in the JFC; verify zero drops per
   sanity gate 2. Fallback: chunked capture (several shorter recordings
   stitched together offline).
2. **`-XX:-UseTLAB` + JIT interaction surprises.** In theory same bytecode →
   same app-level allocations; in practice escape analysis can shift.
   Mitigation: the cross-check against `-Xlog:gc` (sanity gate 1) catches
   this. If JFR count differs from GC bytes by > 5%, something in the
   allocation path is not being observed.
3. **xalan RSS gap turning out to be real.** If C xalan legitimately has a
   60× smaller working set than Java xalan, the benchmark is not testing GC
   pressure in the same regime. Requires either a thesis caveat
   ("c-xalan measures equivalent allocation flow but not equivalent peak
   residency") or a port fix (hold DOM + result trees resident across all
   17 files instead of streaming). Out of scope for this validation, but
   this work is how we find out.
4. **Luindex byte ratio below 1.0.** Java luindex is 1.8× faster than C
   luindex; if Java *also* allocates less than C, that would be surprising.
   Most likely explanation if it happens: Java Lucene interns strings
   aggressively, C does not. Worth a sentence, not a fix.

## Execution Order

1. Build tooling: `java_alloc_profile.py`, `alloc_fidelity_report.py`, the
   JFC file, and the C-side JSON wrapper. ~1 day.
2. Smoke-test on c-biojava (cheap, already byte-identical at output level —
   highest confidence the tooling produces sensible numbers). ~0.5 day.
3. Aggregate captures on the four sanity-check benchmarks. ~0.5 day.
4. Deep-dive captures in order luindex → lusearch → xalan (smallest first,
   so tooling bugs surface before the expensive run). ~1 day each, plus
   investigation time for surprises.
5. Write scorecard section + per-benchmark FIDELITY.md updates. ~0.5 day.

Total: ~4 days of focused work, ~1 week calendar with rerun buffer.

## Open Questions

None. Every decision point was resolved during brainstorming. If a capture
produces a `flagged` verdict that can't be explained by language-level
overhead, the response is documented in the thesis — it is not a reason to
restart this spec.
