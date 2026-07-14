# perf_harness

Cross-language performance measurement harness for the Hertz & Berger
replication. It runs the active C/C++ ports and matching Java DaCapo
benchmarks under `perf stat`, samples RSS, and produces a JSONL+CSV+plots
results bundle.

**Linux only.** Requires `perf`, `/proc`, and a stock JDK 21+. `taskset` is
only needed for registry entries with `c.pin_cpu: true`.

## Quick start

```bash
# from benchmarks/ on a Linux host
python3 -m perf_harness.run_harness --size small --trials 5
python3 -m perf_harness.aggregate perf_harness/results/<timestamp>
python3 -m perf_harness.plots     perf_harness/results/<timestamp>
```

## Host setup

1. Install `perf`:
   ```bash
   sudo apt install linux-tools-common linux-tools-generic linux-tools-$(uname -r)
   ```
2. Allow unprivileged perf access:
   ```bash
   sudo sysctl -w kernel.perf_event_paranoid=1
   ```
3. Install Python deps:
   ```bash
   pip install pyyaml matplotlib numpy pytest
   ```
4. Build C benchmarks and allocator variants:
   ```bash
   ./scripts/build_all_variants.sh
   ```
5. Verify the registry loads:
   ```bash
   python3 -c "from perf_harness.registry import load_registry; print(len(load_registry('perf_harness/benchmarks.yaml')), 'benchmarks')"
   ```

## CLI flags

| Flag | Default | Description |
|---|---|---|
| `--size` | `small` | DaCapo size: `small`, `default`, `large` |
| `--trials` | `5` | Trials per (benchmark, config). Trial 0 is dropped unless `--keep-first`. |
| `--keep-first` | off | Keep trial 0 (do not drop the cold-cache outlier). |
| `--benchmarks` | all | Comma-separated subset (`lusearch,sunflow`). |
| `--tag-filter` | `core` | Tag filter from `benchmarks.yaml`. |
| `--java-configs` | `g1,parallel,zgc,serial` | Stock Java GCs to run. |
| `--c-allocators` | `glibc,mimalloc,jemalloc` | C allocator variants. Auto-skipped if binary missing. |
| `--opt-levels` | `O2` | Comma-separated native optimization levels to run. |
| `--with-asan` | off | Add ASan perf-axis variants per optimization level. |
| `--asan-correctness-only` | off | Run one ASan correctness pass per benchmark without `perf stat`. |
| `--java-heap-sizes` | unset | Comma-separated Java heap sweep, for example `64m,128m,256m,512m,1g`. |
| `--java-iters` | unset | Override DaCapo `-n N`; useful for single-shot validation. |
| `--with-oracle-gc` | off | Add Oracle GC config (interpreter mode, very slow). |
| `--java-path` | `$JAVA_HOME/bin/java` | Path to stock JDK. |
| `--dacapo-jar` | `dacapo-23.11-MR2-chopin.jar` | DaCapo jar location. |
| `--oracle-runner` | `../run_oracle_gc.sh` | Path to Oracle GC runner script. |
| `--cpu` | `0` | CPU to use for native entries with `c.pin_cpu: true`. |
| `--rss-interval-ms` | `20` | RSS poller interval. |
| `--output-dir` | `perf_harness/results/<UTC timestamp>` | Where to write outputs. |
| `--dry-run` | off | Print the matrix and commands without executing. |

## Outputs

For each run, the harness writes:
- `run_info.txt` — kernel, CPU, JDK version, git SHAs, args
- `raw.jsonl` — one line per executed run (ground truth, flushed after every line)
- `failures.log` — skips, crashes, timeouts
- `summary.csv` — long-format aggregated stats (median, MAD, mean, stdev) per (benchmark, config, metric)
- `plots/*.png` — bar charts per metric + RSS-over-time line plots

`aggregate.py` and `plots.py` are pure functions of `raw.jsonl`, so you can re-run them on an old results directory without re-running benchmarks.

## Plot Reference

`python3 -m perf_harness.plots <results_dir>` writes plots under
`<results_dir>/plots/`. Plots are generated only when the required metric or
configuration exists in `raw.jsonl`, so not every results bundle will contain
every file listed here.

Per-benchmark files under `plots/<benchmark>/`:

| File | What it shows | How to read it |
|---|---|---|
| `wall_seconds.png` | Median end-to-end process wall time per config, with MAD error bars. | Best for native-vs-Java total runtime, but Java includes JVM startup, warmup iterations, JIT, measured iteration, and shutdown. |
| `dacapo_iter_seconds.png` | Median DaCapo-reported measured iteration time per Java config. | Best for Java steady-state comparisons because warmup/startup are excluded. Native configs usually do not have this metric. |
| `peak_rss_kb.png` | Median peak resident set size per config. | Compares maximum OS-visible memory footprint; for Java this is process RSS, not just live heap. |
| `perf_cycles.png` | Median CPU cycles from `perf stat`. | Hardware work proxy; Java values include the whole JVM process unless using iteration-specific metrics elsewhere. |
| `perf_page-faults.png` | Median page faults. | Highlights paging, mmap, class loading, and data/input effects. High values can indicate cold-cache or memory-mapping behavior. |
| `perf_cache-misses.png` | Median hardware cache misses. | Broad cache-locality signal; architecture and perf-event availability affect comparability. |
| `perf_LLC-load-misses.png` | Median last-level-cache load misses. | More specific memory hierarchy pressure than total cache misses. |
| `perf_dTLB-load-misses.png` | Median data TLB load misses. | Captures address-translation pressure, often from large heaps, scattered structures, or mmap-heavy code. |
| `perf_l1d_cache_refill.png` | Median ARM-style L1 data-cache refill events. | Used on aarch64 hosts where generic x86 events are unavailable or mapped differently. |
| `perf_l1d_tlb_refill.png` | Median ARM-style L1 data-TLB refill events. | ARM analogue for data TLB pressure. |
| `perf_l2d_cache_refill.png` | Median ARM-style L2 data-cache refill events. | ARM memory-hierarchy pressure signal. |
| `perf_context-switches.png` | Median context switches. | Useful for spotting scheduler noise, Java helper-thread activity, or blocking behavior. |
| `rss_over_time.png` | Two-panel RSS time series: top panel shows native configs plus one best Java run per GC; bottom panel zooms native-only. | Use this to see memory growth shape, peaks, and whether Java/native curves are in the same range. |
| `rss_over_time_O0.png` ... `rss_over_time_O3.png` | RSS time series split by native optimization level. | Reduces line clutter when comparing allocator behavior at a fixed optimization level. |
| `summary.txt` | Plain-text median +/- MAD table for all tracked metrics. | Fast audit view for metrics that do not have dedicated plots. |

Heap-sweep files under `plots/<benchmark>/`:

| File | What it shows | How to read it |
|---|---|---|
| `heap_sweep.png` | Java wall time vs `-Xmx`, with native C/C++ median wall times as horizontal reference lines. | Reproduces the classic GC-overhead shape, but Java wall time includes startup and warmup. |
| `heap_sweep_vs_cpp.png` | Same as `heap_sweep.png`, but only C++ baselines are drawn. | Used when comparing Java to class-graph C++ ports rather than C ports. |
| `heap_sweep_normalized.png` | Java wall time divided by `c-glibc` wall time; x-axis is heap size divided by each GC's smallest heap. | Hertz-and-Berger-style normalized view. `1.0` means equal to the C glibc baseline. |
| `heap_sweep_normalized_vs_cpp.png` | Normalized heap sweep with C++ reference lines. | Shows whether Java+GC approaches or exceeds the C++ port baseline. |
| `heap_sweep_dacapo_normalized.png` | Same normalized view, but Java y-values use DaCapo measured iteration time instead of process wall time. | Better for steady-state GC overhead because JVM startup/JIT/warmup are excluded. |
| `heap_sweep_dacapo_normalized_vs_cpp.png` | DaCapo-iteration normalized view with C++ references. | Best paper-facing view for Java steady-state vs C++ ports. |
| `heap_sweep_iter.png` | Raw Java DaCapo iteration time vs `-Xmx`, with native wall-time baselines. | Direct non-normalized view of measured Java iteration time against native single-iteration time. |
| `heap_sweep_iter_vs_cpp.png` | Same as `heap_sweep_iter.png`, but only C++ baselines are drawn. | Useful for C++ supplement plots. |

Optimization and allocator files:

| File | What it shows | How to read it |
|---|---|---|
| `exec_time_by_opt.png` | Per-benchmark grouped bars for `O0` through `O3`, split by `glibc`, `mimalloc`, `jemalloc`, and `asan`. | Shows optimization sensitivity and allocator sensitivity in one chart. |
| `exec_time_at_O0.png` ... `exec_time_at_O3.png` | Per-benchmark allocator/ASan comparison at one optimization level. | Cleaner than `exec_time_by_opt.png` when focusing on a single compiler level. |
| `exec_time_glibc_by_opt.png` | Per-benchmark glibc runtime progression from `O0` to `O3`. | Shows how much the compiler alone matters under the default allocator. |
| `exec_time_mimalloc_by_opt.png` | Per-benchmark mimalloc runtime progression from `O0` to `O3`. | Shows whether optimization sensitivity changes under mimalloc. |
| `exec_time_jemalloc_by_opt.png` | Per-benchmark jemalloc runtime progression from `O0` to `O3`. | Shows whether optimization sensitivity changes under jemalloc. |
| `plots/allocator_deepdive.png` | Top-level composite across benchmarks: `O2` and `O3` allocator bars plus percent delta vs glibc. | Quick view of whether mimalloc/jemalloc improve or regress runtime relative to glibc. |
| `plots/asan_overhead.png` | Top-level overlay of ASan bars over glibc bars by benchmark and optimization level. | Estimates sanitizer overhead and catches cases where ASan changes runtime shape materially. |

Cross-benchmark overview files under `plots/`:

| File | What it shows | How to read it |
|---|---|---|
| `overview_wall_seconds.png` | Wall-time bars for all benchmarks and configs. | Broad suite-level runtime comparison. Be careful comparing Java and native because Java wall time includes JVM lifecycle cost. |
| `overview_dacapo_iter_seconds.png` | DaCapo measured iteration time across benchmarks. | Suite-level Java steady-state comparison; native configs normally appear only if they emit this metric. |
| `overview_peak_rss_kb.png` | Peak RSS across benchmarks. | Suite-level memory footprint comparison. |
| `overview_perf_cycles.png` | CPU cycles across benchmarks. | Suite-level hardware work comparison. |
| `overview_perf_page-faults.png` | Page faults across benchmarks. | Highlights input/cold-cache/page-mapping differences. |
| `overview_perf_cache-misses.png` | Cache misses across benchmarks. | Broad suite-level locality comparison. |
| `overview_perf_LLC-load-misses.png` | Last-level-cache load misses across benchmarks. | Suite-level memory-hierarchy pressure. |
| `overview_perf_dTLB-load-misses.png` | Data TLB misses across benchmarks. | Suite-level address-translation pressure. |
| `overview_perf_l1d_cache_refill.png` | ARM L1 data-cache refills across benchmarks. | aarch64 locality comparison. |
| `overview_perf_l1d_tlb_refill.png` | ARM L1 data-TLB refills across benchmarks. | aarch64 TLB-pressure comparison. |
| `overview_perf_l2d_cache_refill.png` | ARM L2 data-cache refills across benchmarks. | aarch64 L2 pressure comparison. |
| `overview_rss_<benchmark>.png` | Top-level copy of each benchmark's focused RSS time-series plot. | Convenient when scanning all benchmark RSS curves from one directory. |

## What `perf stat` measures for Java runs

`perf stat` wraps the **entire** `java` process: JVM startup, class loading, JIT compilation, all warmup iterations, the measured iteration, and JVM shutdown. It is **not** restricted to the iteration that DaCapo reports as "the measurement."

- **Cross-Java-config comparisons are valid.** All collectors do the same `-n K` warmup, so the ranking of `cycles`, `cache-misses`, etc. between G1, Parallel, ZGC, Serial reflects real collector differences.
- **Absolute C-vs-Java magnitudes are inflated on the Java side** by roughly a factor of `K`. Use the `dacapo_iter_ms` field (DaCapo's own iteration-N report) plus `wall_seconds` to scale perf-stat counters when comparing across languages.

A future enhancement (see spec §12) can use DaCapo's Callback API plus `perf stat --control=fifo:...` to gate counters to just the measured iteration. Out of scope for v1.

## Why median + MAD instead of mean + stdev

Java GC produces long-tail pause-time outliers that skew the mean of small-N samples. Median + MAD is robust to those outliers. The aggregator stores both, so you can pick whichever fits your analysis.

## Adding a new benchmark

Append an entry to `benchmarks.yaml`:

```yaml
- name: mybench
  tags: [core]   # or a custom tag, then run with --tag-filter
  description: "..."
  c:
    cwd: c-mybench
    binary: ./mybench
    args: ["-s", "{size}"]
    pin_cpu: false
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 5
  java:
    dacapo_name: mybench
    warmup_iterations:
      small: 5
    expected_seconds:
      small: 30
    oracle_csv: "../oracles/mybench_{size}_liveness.csv"  # optional
```

That's the only change. The harness picks it up automatically.

## CPU split: main program vs external library (`cpu_profile.py`)

Answers "how much of a benchmark runs in its own driver versus the external
library it drives?" by sampling the DaCapo JVM with JFR (`jdk.ExecutionSample`)
and attributing each self-sample to its leaf frame's package.

Unlike the perf harness, this needs **no Linux perf/taskset/`/proc`** — JFR method
sampling is native on macOS, and the main-vs-library *ratio* is a property of the
workload + JIT, not the OS, so it is legitimate to run here (wall-clock/RSS are
not; keep those on Linux). It resolves `java`/`jfr` from `JAVA_HOME` (or macOS
`java_home`), so the JDK tools need not be on `PATH`.

```bash
python3 -m perf_harness.cpu_profile --bench luindex --size default --iterations 3
python3 -m perf_harness.cpu_profile --bench luindex,zxing --size small
# aggregate everything captured at a size into a Markdown + CSV table:
python3 -m perf_harness.cpu_table --size default --out perf_harness/results_cpu_split/cpu_split_default
```

Each sample's leaf class is bucketed as:

- **main** — the benchmark's own driver (`org.dacapo.<name>.*`)
- **harness** — DaCapo scaffolding (`org.dacapo.harness.*`: timing, input MD5,
  setup). One-time measurement overhead, **not** the workload, so the reported
  *workload split* excludes it. On small inputs `Benchmark.getMD5()` can dominate
  raw samples — the tool warns when harness ≥ 25% so you raise `--iterations`/`--size`.
- **jdk** — platform classes (`java.*`, `jdk.*`, `sun.*`, `com.sun.*`, `javax.*`)
- **library** — *everything else*: the external framework/library the benchmark
  drives. Making library the default bucket means the split is correct for all 22
  DaCapo benchmarks without an exhaustive prefix list. `LIBRARY_PREFIXES` in
  `cpu_parsers.py` names each benchmark's principal library for documentation.

Output: `results_cpu_split/<bench>_<size>_cpu.json` (raw `bucket_percent`,
harness-excluded `workload_percent`, and `top_classes` for spot-checking what the
library bucket contains) plus a stdout table.

Some server benchmarks refuse to run on a current JDK. Use an older one and pass
the flags they demand:

```bash
JDK21=/Library/Java/JavaVirtualMachines/amazon-corretto-21.jdk/Contents/Home
python3 -m perf_harness.cpu_profile --bench cassandra --size default \
    --java-home "$JDK21" --jvm-arg=-Djava.security.manager=allow
```

`--reparse` re-buckets an existing `.jfr` (e.g. after changing the classifier)
without re-running the benchmark.

Example (luindex, default, macOS): workload split ≈ **74% Lucene, 25% JDK,
0.3% driver** — the "main program" is a thin driver; essentially all the
workload is the library. Across all runnable DaCapo benchmarks the driver is
≤1%. IntelliJ's bundled profiler (JFR/async-profiler mode) gives the same flame
graph for visual cross-checking, but not the scriptable per-package number.

## Tests

```bash
python3 -m pytest perf_harness/tests/ -v
```

The unit tests are macOS-runnable, including `test_cpu_parsers.py` (the CPU-split
package bucketing). End-to-end perf runs must run on a Linux host; `cpu_profile.py`
is the exception and runs on macOS.
