# perf_harness — Cross-Language Performance Measurement Harness

**Date:** 2026-04-11
**Status:** Design approved, implementation pending
**Scope:** New top-level tool under `benchmarks/perf_harness/` that runs the core C and Java DaCapo benchmarks under `perf stat` and collects wall time, CPU counters, cache behavior, peak memory, and memory-over-time curves for side-by-side comparison.

---

## 1. Motivation

The Hertz & Berger (OOPSLA 2005) replication needs publication-quality performance numbers comparing:

- **C + malloc/free** (the ground-truth explicit-MM baseline — the ports under `benchmarks/c-*`)
- **Java + GC** (real-world cost of garbage collection — multiple collectors)
- **Java + Oracle GC** (optional, simulates paper's "oracular" explicit-MM inside the JVM)

Existing infrastructure (`benchmarks/c-*/benchmark.sh`, `run_allocator_experiment.py`, `experiment.py`) can run individual benchmarks but does not collect hardware performance counters, does not produce a unified cross-language comparison matrix, and does not handle JIT warmup for Java in a DaCapo-idiomatic way. This spec fills that gap with a single driver that produces a reproducible, publication-grade results bundle in one invocation.

## 2. Goals

- One command to collect wall time, CPU counters, cache behavior, memory footprint, and memory-over-time for all core benchmarks in both languages
- DaCapo-idiomatic JIT warmup for Java runs (`-n N` iterations, measure iteration N)
- Multiple C allocator variants (glibc, mimalloc, jemalloc) in one pass
- Four Java GC configurations by default (G1, Parallel, ZGC, Serial), plus optional Oracle GC
- Median + MAD statistics across trials, cold-cache outlier dropped
- Registry-driven benchmark set: adding a new benchmark is a one-entry YAML change
- JSONL raw output + CSV summary + matplotlib bar plots and RSS-over-time curves

## 3. Non-Goals

- Docker / containerization. The harness runs on a real Linux host (decided in Q1 of brainstorming).
- Gem5 integration. The existing `experiment.py` / `gem5_runner.sh` pipeline is separate and untouched.
- Heap-size sweeps. Each Java GC runs with JVM default heap sizing; sweeps were explicitly ruled out as scope creep.
- Interactive dashboards, HTML reports, Jupyter notebooks.
- Statistical significance tests (t-tests, bootstrap CIs). Raw JSONL is preserved so this can be added post-hoc without re-running.
- Remote / cluster submission. The operator runs the harness directly on the Linux host.
- Cross-platform support. Linux `perf` and `/proc` are hard dependencies.

## 4. Host Requirements

- **OS**: Linux x86_64 with a kernel that exposes hardware perf counters (`/proc/sys/kernel/perf_event_paranoid <= 1` for unprivileged use, or run as root).
- **Tools**: `perf` (linux-tools-common), `taskset`, `python3 >= 3.10`, `pyyaml`, `matplotlib`, `numpy`.
- **JDKs**:
  - A stock JDK 21+ for the G1/Parallel/ZGC/Serial runs (any distribution).
  - The modified Corretto-25 at `../corretto-25/build/.../jdk/bin/java` for Oracle GC runs (only needed if `--with-oracle-gc` is set).
- **Benchmarks built**: all C binaries under `benchmarks/c-*/` built with their Makefiles, including the allocator variants (`make allocator-variants`). DaCapo jar at `benchmarks/dacapo-23.11-MR2-chopin.jar`.
- **Determinism switches**: harness will set `taskset -c 0`, and if `schedtool` is available, escalate to SCHED_FIFO priority 1 to minimize context-switch noise.

## 5. Directory Layout

```
benchmarks/
└── perf_harness/
    ├── benchmarks.yaml         # benchmark registry
    ├── run_harness.py          # main driver
    ├── measure.py              # perf-stat wrapper, RSS poller, subprocess runner
    ├── aggregate.py            # JSONL → CSV + plots
    ├── README.md               # usage, host setup, event-list explanation
    └── results/
        └── <UTC timestamp>/
            ├── run_info.txt    # env snapshot: kernel, cpu, jvm versions, git SHA
            ├── raw.jsonl       # one line per completed run (ground truth)
            ├── failures.log    # crashes, timeouts, missing files
            ├── summary.csv     # long-format aggregated metrics
            └── plots/
                ├── time.png
                ├── cache_misses.png
                ├── peak_rss.png
                ├── ...
                └── rss_over_time_<benchmark>.png
```

The harness lives inside the `benchmarks/` git repo. Oracle GC support reaches one level up into `../corretto-25/` and `../run_oracle_gc.sh` — this is a deliberate cross-repo reach, not a packaging mistake, because the modified JVM is a parent-level artifact in the overall study.

## 6. Benchmark Registry (`benchmarks.yaml`)

YAML list of benchmark entries. The core set has seven entries tagged `core`. Adding a new benchmark is a single append.

```yaml
- name: lusearch
  tags: [core]
  description: "Lucene BM25 text search over pre-built luindex corpus"

  c:
    cwd: c-lusearch                     # relative to benchmarks/
    binary: ./lusearch                  # or lusearch_mimalloc, lusearch_jemalloc
    args: ["-s", "{size}"]              # {size} substituted at runtime
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 30
      large: 300

  java:
    dacapo_name: lusearch
    warmup_iterations:                  # DaCapo -n; measurement = last iteration
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/lusearch_{size}_liveness.csv"  # optional
    expected_seconds:
      small: 5
      default: 60
      large: 600
```

Core entries (Q4 outcome): `luindex`, `lusearch`, `sunflow`, `xalan`, `h2`, `zxing`, `pmd`. `c-fop` and `c-avrora` are deliberately excluded from `core` because their Phase-1 scope is not comparable to full DaCapo.

The harness filters with `--tag-filter core` (default). Future benchmarks (c-fop phase 2, c-avrora phase 2, any new port) get appended with `tags: [core]` or a different tag for a narrower run.

If a registry entry's binary or jar is missing at startup, that entry is skipped with a warning in `failures.log`. Missing `oracle_csv` only suppresses Oracle GC for that benchmark, not the rest of its configs.

## 7. Run Matrix

For each benchmark in the filtered set, for each trial `t ∈ [1..N]`:

| Language | Config | Command shape |
|---|---|---|
| C | `glibc`, `mimalloc`, `jemalloc` | `./<binary_variant> -s <size>` |
| Java | `g1` | `java -XX:+UseG1GC -jar dacapo.jar -s <size> -n <warmup+1> <name>` |
| Java | `parallel` | `java -XX:+UseParallelGC ...` |
| Java | `zgc` | `java -XX:+UseZGC ...` |
| Java | `serial` | `java -XX:+UseSerialGC ...` |
| Java (opt-in) | `oracle-gc` | `../run_oracle_gc.sh <oracle.csv> -jar dacapo.jar -s <size> -n 1 <name>` |

Flags controlling the matrix:

- `--size {small,default,large}` (default `small`)
- `--trials N` (default `10`)
- `--keep-first` (default: drop trial 1 as cold-cache outlier)
- `--benchmarks a,b,c` (default: all in `--tag-filter`)
- `--tag-filter core` (default `core`)
- `--java-configs g1,parallel,zgc,serial` (default: all four)
- `--with-oracle-gc` (default off — Oracle GC is slow and interpreter-only)
- `--c-allocators glibc,mimalloc,jemalloc` (default: all three; unavailable ones auto-skipped)
- `--dry-run` (print matrix, don't execute)
- `--output-dir PATH` (default: `perf_harness/results/<UTC timestamp>/`)

Oracle GC runs are always labeled `config: "oracle-gc (interpreter)"` in output and are plotted on a secondary panel so they are not visually confused with JIT-compiled configs.

## 8. Per-Run Lifecycle

For each `(benchmark, config, trial)` tuple:

1. **Prep**: one throwaway run of the same command (not measured). Purpose: populate the OS page cache for input data files so the first measured trial is not systematically slower.
2. **Launch**: `taskset -c 0 perf stat -x, -e <event_list> -- <cmd>` via `subprocess.Popen`. Start an RSS-polling thread that reads `/proc/<pid>/status` every 20 ms and appends `(monotonic_ns, VmRSS_kB)` to a list.
3. **Timeout guard**: wall-time timeout = `10 × expected_seconds[size]`. On timeout, SIGTERM, then SIGKILL after 5 s, record as `status: "timeout"` and move on.
4. **Harvest**:
   - Parse `perf stat -x,` CSV output (stderr) into a metric dict. Values reported as `<not supported>` or `<not counted>` become JSON `null`.
   - `peak_rss_kb = max(rss_samples)`.
   - `rss_curve = downsample(rss_samples, 100)` (uniform decimation to bound JSONL row size).
   - For Java runs: parse DaCapo stderr for the iteration-N time report (the JIT-warm measurement).
   - For C runs with `--alloc-stats`: parse the alloc-tracker summary.
5. **Write**: emit one JSON object to `raw.jsonl`, `flush()` immediately so a mid-run crash preserves completed data.

## 9. Measurement Set

**perf events** (single `perf stat` invocation, comma-separated). Events are passed as a flat list rather than a PMU group (`{...}`) so that `perf` multiplexes and scales any events it cannot schedule simultaneously, rather than failing the whole run on hosts with fewer than 8 general-purpose counters:

```
task-clock,cycles,instructions,
cache-references,cache-misses,
LLC-loads,LLC-load-misses,
dTLB-load-misses,iTLB-load-misses,
branch-instructions,branch-misses,
page-faults,minor-faults,major-faults,
context-switches,cpu-migrations
```

When the CPU cannot schedule the full group, `perf` multiplexes and reports scaled values; the harness records both the raw and scaled columns. If a counter is reported as unsupported, the JSONL value is `null` (not `0`, which would corrupt aggregates).

**Additional metrics** recorded per run:

- `wall_time_seconds` — from `perf stat`'s `task-clock` / 1000.
- `peak_rss_kb` — from `/proc/<pid>/status` poller.
- `rss_curve` — downsampled `(t_ns, rss_kb)` pairs (100 points max).
- `dacapo_iter_ms` — DaCapo's own iteration-N report (Java only).
- `alloc_count`, `alloc_bytes` — from `--alloc-stats` (C only, when supported).
- `exit_code`, `status`, `stderr_tail` (last 2KB), `command`, `env_hash`.

## 10. Aggregation (`aggregate.py`)

Reads `raw.jsonl`, emits:

- `summary.csv` — long format with columns `benchmark, config, size, metric, n_trials, median, mad, min, max, mean, stdev`. One row per `(benchmark, config, metric)`.
- `plots/*.png` — matplotlib, no seaborn. One bar chart per metric, x-axis = benchmarks, bars grouped and colored by config. One RSS-over-time line plot per benchmark showing all configs overlaid. Oracle GC gets its own panel.

Aggregation is a pure function of `raw.jsonl`, so the operator can re-run `aggregate.py` on an old results directory without re-running benchmarks.

## 11. Statistics

- Default **10 trials**. Drop trial 1 (cold-cache outlier). Effective `N=9`.
- Drop-first only applies when `trials > 1`. Running `--trials 1` keeps the single trial and skips dropping; the operator is trusted to know what they're asking for.
- Report **median + MAD** rather than mean + stdev. Median + MAD is robust to GC-spike outliers that skew the mean of small-N samples, which matters because Java runs have long-tail pause-time behavior.
- `--keep-first` disables the drop when the operator wants to see cold-start effects even with `trials > 1`.

## 12. JIT Warmup for Java

Use DaCapo's built-in iteration mechanism: `-n <K>` runs the benchmark K times and reports each iteration's time separately. The harness measures only the **last** iteration (K-1 warmups, 1 measured), which is DaCapo's standard methodology and lets JIT tiered compilation reach steady state before measurement.

Defaults per size:
- `small`: `-n 5` (4 warmup + 1 measured)
- `default`: `-n 3` (2 warmup + 1 measured)
- `large`: `-n 2` (1 warmup + 1 measured)

**Important scope limitation — what `perf stat` actually measures for Java.** `perf stat` wraps the **entire `java` process**, which includes JVM startup, class loading, JIT compilation, all warmup iterations, the measured iteration, and JVM shutdown. It is **not** restricted to the final iteration. This has two consequences:

1. **Cross-Java-config comparisons are valid.** All four collectors run the same `-n K` iteration count and experience similar warmup shapes, so the ranking of `cycles`, `cache-misses`, etc. between G1/Parallel/ZGC/Serial on the same benchmark reflects real collector differences.
2. **Absolute C-vs-Java magnitudes are inflated on the Java side.** The C process does one iteration; the Java process does `K` iterations plus JIT work. Comparing raw `cache-misses` counts directly would overstate Java's cache cost by roughly a factor of `K`.

For absolute comparisons, use the DaCapo-reported iteration-N **wall time** (scraped from stderr, stored as `dacapo_iter_ms` in the JSONL) alongside `perf stat`'s whole-process wall time to compute a ratio, and scale perf-stat counters by that ratio as a first-order correction. The harness does not do this scaling automatically — it stores both raw numbers and leaves the post-processing to `aggregate.py` so the math is inspectable.

**Future enhancement (deferred, not in this spec):** precise per-iteration counter isolation via DaCapo's Callback API plus `perf stat --control=fifo:ctl,ack`. A tiny Java callback emits `enable\n` to the control FIFO at iteration-N start and `disable\n` at iteration-N end, gating `perf` to count only the measured iteration. This is cleaner but adds a Java subproject and a custom harness flag, and is out of scope for the initial cut.

**Oracle GC exception**: Oracle GC runs with `-Xint` (interpreter only). `-n 1` is forced, and the run is labeled `(interpreter)` everywhere. Its wall time is not directly comparable to JIT'd configs, and the harness does not attempt to normalize.

## 13. Error Handling

| Failure mode | Behavior |
|---|---|
| C binary missing | Skip that benchmark's C rows; record in `failures.log` |
| DaCapo jar missing | Abort startup with a clear error |
| Missing `oracle.csv` with `--with-oracle-gc` | Skip Oracle GC for that benchmark, continue with other configs |
| Subprocess non-zero exit | Record `status: "crashed"`, `stderr_tail`, continue |
| Timeout | SIGTERM + SIGKILL, record `status: "timeout"`, continue |
| Missing perf event | Record `null` in that cell, continue |
| Out-of-disk on results dir | Abort with clear error |
| `/proc/sys/kernel/perf_event_paranoid > 1` | Abort at startup with instructions to fix |

All per-run failures preserve partial data: `raw.jsonl` is flushed after every run, so killing the harness mid-run and re-running `aggregate.py` still produces a meaningful summary over completed trials.

## 14. Determinism & Noise Control

- `taskset -c 0` pins every subprocess to CPU 0
- `schedtool -R -p 1` (if installed) elevates to SCHED_FIFO
- Page-cache warm-up before each trial (one discarded throwaway run)
- `env_hash` column in JSONL hashes the subset of environment variables the harness cares about, so runs from different shells are comparable
- `run_info.txt` records: kernel version, `/proc/cpuinfo` model, stock JDK version, Corretto build SHA if Oracle GC is used, git SHA of `benchmarks/`, git SHA of `../corretto-25/` (if Oracle GC is used), governor/frequency settings

The harness does **not** attempt to disable frequency scaling or turbo boost; that is the operator's responsibility and will be flagged in `run_info.txt` if detected as enabled.

## 15. Interactions With Existing Code

- **Reads**: `benchmarks/c-*/` built binaries, `benchmarks/dacapo-23.11-MR2-chopin.jar`, optionally `../oracles/*.csv`, optionally `../corretto-25/build/.../jdk/bin/java` via `../run_oracle_gc.sh`.
- **Writes**: only to `benchmarks/perf_harness/results/`. No writes to `c-*/` or parent directories.
- **Does not modify**: `experiment.py`, `run_allocator_experiment.py`, `benchmark.sh` — these remain for their existing use cases.

## 16. Open Questions

None. All design decisions were resolved in the brainstorming flow (Q1–Q4). Any open questions that surface during implementation go into the implementation plan, not this spec.
