# Revisit Quantifying GC Benchmarks

This repository contains native C and C++ ports of selected DaCapo Java
benchmarks, plus a performance harness used to compare Java garbage-collected
execution against explicit native memory management.

The repo is research code. Some ports are paper-facing measurement targets,
some are validation prototypes, and some are parked because they are not
allocator-faithful enough for the current study.

## Repository Layout

| Path | Purpose |
| --- | --- |
| `c-*` | C benchmark ports. Most have a local `Makefile` and a CMake target. |
| `cpp-*` | C++ ports and experiments for class-graph / shared-pointer variants. |
| `perf_harness/` | Linux performance harness, benchmark registry, aggregation, and plotting. |
| `docs/` | Allocation-fidelity notes and design / execution plans. |
| `scripts/` | Batch build helpers for allocator and optimization-level variants. |

Large benchmark inputs such as DaCapo, Renaissance, SPECjvm, generated indexes,
build products, raw JFRs, and scratch results are intentionally ignored.

## Data Setup

Benchmark suites and generated benchmark data are not committed. A fresh clone
needs a local DaCapo checkout/extraction before Java comparisons, large-size
native runs, or generated fixture tests will work.

Expected local layout from the repo root:

```text
dacapo-23.11-MR2-chopin.jar
dacapo-23.11-MR2-chopin/
```

Download the full DaCapo 23.11 MR2 Chopin suite yourself, place the jar at the
repo root, and extract it so `dacapo-23.11-MR2-chopin/dat/...` and
`dacapo-23.11-MR2-chopin/jar/...` exist locally. The repository intentionally
does not publish the DaCapo jar, DaCapo data directory, generated Lucene
indexes, raw JFR captures, or large generated golden outputs.

Useful regeneration commands:

```bash
(cd c-biojava && make setup-data && make generate-goldens)
bash cpp-lusearch/test_fixtures/build_fixture.sh
```

Those commands require the local DaCapo extraction above. They recreate large
files that are ignored by Git.

## Benchmark Status

### Active Perf-Harness Benchmarks

These entries are in `perf_harness/benchmarks.yaml` and are the current
measurement surface:

| Harness name | Native path | Status |
| --- | --- | --- |
| `luindex` | `c-luindex` | Working; strongest allocator-fidelity case. |
| `lusearch` | `c-lusearch` | Working; output-oriented, allocation-divergent caveat. |
| `sunflow` | `c-sunflow` | Working; compute-heavy, allocation-divergent caveat. |
| `xalan` | `c-xalan` | Working; bytes close, RSS caveat. |
| `h2` | `c-h2` | Working; harness entry exists, heap sizing required for Java default/large. |
| `graphchi` | `c-graphchi` | Working for small/default; large is not completed. |
| `biojava` | `c-biojava` | Working; output-equivalent, allocation-divergent caveat. |
| `zxing` | `c-zxing` | Working; broadly comparable but not exact allocator fidelity. |
| `luindex-cpp` | `cpp-luindex` | Experimental C++ Lucene indexing port. |
| `lusearch-cpp` | `cpp-lusearch` | Experimental C++ Lucene search port. |
| `biojava-cpp-a1`, `biojava-cpp-a3` | `cpp-biojava` | Experimental C++ BioJava pilot variants. |

See `docs/allocation-fidelity.md` for the current allocation-pressure
scorecard. The short version: `luindex` is the cleanest GC-vs-malloc
comparison; `graphchi` and `zxing` are caveated but usable; `xalan`,
`lusearch`, `sunflow`, and `biojava` are output-equivalent but materially
allocation-divergent.

### In Progress

| Path | Current state |
| --- | --- |
| `c-fop` | Phase 1 XSL-FO to minimal PDF pipeline. It validates `helloworld.fo`, but is not a full DaCapo FOP port. |
| `c-avrora` | Phase 1 AVR ELF loader / interpreter core. It validates traces for early instructions, but does not include full peripherals, radio, or multi-mote execution. |
| `cpp-sunflow` | C++ Sunflow skeleton and unit-tested math/core types. Not a complete benchmark port. |
| `c-graphchi` large size | Small/default are implemented; large Netflix-scale execution remains future work. |

### Parked / Abandoned For Current Measurements

| Path | Reason |
| --- | --- |
| `c-pmd` | Prototype exists and has tests, but it is not in the active perf-harness registry or current allocation-fidelity table. Treat it as parked unless explicitly revived. |
| `oldstuff/` | Archived local experiments; ignored and not part of the publishable benchmark surface. |

## Prerequisites

For local builds:

- CMake 3.16+
- C11 and C++17 compilers
- Python 3.10+
- `pytest`
- Optional: ICU4C for Lucene-derived ports
- Optional: `mimalloc`, `jemalloc`, `tcmalloc` development packages
- JDK 21+ and `dacapo-23.11-MR2-chopin.jar` for Java comparisons

For full perf-harness runs on Linux:

- `perf`
- `taskset`
- `/proc`
- permission for unprivileged perf events, often:

```bash
sudo sysctl -w kernel.perf_event_paranoid=1
```

macOS is useful for compile/test iteration, but the perf harness is Linux-only.

## Build

Use CMake for the whole tree:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Many C ports also support their local `Makefile`:

```bash
cd c-luindex
make
make test
```

Build optimization and allocator variants for the active C ports:

```bash
./scripts/build_all_variants.sh
```

That script expects optional allocators to be installed when building allocator
variants. Missing optional allocator binaries are reported rather than treated
as source-code failures.

## Run Individual Benchmarks

Examples from the repo root:

```bash
(cd c-luindex && ./luindex -s small --alloc-stats)
(cd c-lusearch && ./lusearch -s small -t 1 --alloc-stats)
(cd c-sunflow && ./sunflow -s small -t 1 --output scratch/out.ppm --alloc-stats)
(cd c-xalan && ./xalan -s small -t 1 --alloc-stats)
(cd c-h2 && ./h2 -s small -t 1 --alloc-stats)
(cd c-graphchi && ./graphchi -s small -t 1 --alloc-stats)
(cd c-biojava && ./biojava -s small --alloc-stats)
(cd c-zxing && ./zxing -s small -t 1 --alloc-stats)
```

Some benchmarks require DaCapo input data or generated indexes. If a run fails
with missing input files, use the benchmark-local `Makefile` targets or notes
in that directory to stage data first.

## Perf Harness

`perf_harness` automates cross-language measurement. It reads
`perf_harness/benchmarks.yaml`, builds a run matrix, executes native variants
and Java DaCapo variants, records `perf stat` counters and RSS samples, then
aggregates results into CSV and plots.

The harness can measure:

- Native C/C++ variants by allocator: `glibc`, `mimalloc`, `jemalloc`
- Native optimization levels: `O0`, `O1`, `O2`, `O3`
- Optional ASan correctness/perf axes
- Java collectors: G1, Parallel, ZGC, Serial
- Java heap-size sweeps
- Optional Oracle-GC runner, if configured

Dry-run the matrix:

```bash
python3 -m perf_harness.run_harness \
  --size small \
  --trials 3 \
  --benchmarks luindex,zxing \
  --dry-run
```

Run a small measurement:

```bash
python3 -m perf_harness.run_harness \
  --size small \
  --trials 10 \
  --benchmarks luindex,zxing \
  --java-configs g1,parallel,zgc,serial \
  --c-allocators glibc,mimalloc,jemalloc \
  --opt-levels O2
```

Aggregate and plot:

```bash
python3 -m perf_harness.aggregate perf_harness/results/<timestamp>
python3 -m perf_harness.plots perf_harness/results/<timestamp>
```

Important outputs:

| File | Meaning |
| --- | --- |
| `run_info.txt` | Host, kernel, CPU, JDK, git revision, and harness args. |
| `raw.jsonl` | One JSON record per attempted run. This is the source of truth. |
| `failures.log` | Skips, crashes, timeouts, and missing binaries. |
| `summary.csv` | Aggregated median/MAD/mean/stdev metrics. |
| `plots/` | Generated charts from the aggregated data. |

## Test

Perf harness unit tests:

```bash
python3 -m pytest perf_harness/tests
```

The current harness test suite passes on macOS and does not require Linux perf.
End-to-end performance runs must be done on Linux.

## Notes For Future Work

- Keep `perf_harness/benchmarks.yaml` as the source of truth for active
  measurement entries.
- Do not promote a benchmark into paper-facing status based on output
  equivalence alone; check `docs/allocation-fidelity.md`.
- Keep raw profiler files, JFRs, generated indexes, and build outputs out of
  git unless they are small, stable summaries intended for review.
