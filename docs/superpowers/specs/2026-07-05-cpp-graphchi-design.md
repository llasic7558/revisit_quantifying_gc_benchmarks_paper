# cpp-graphchi: Idiomatic C++ Port of DaCapo's `graphchi` Benchmark — Design

**Status:** Draft
**Date:** 2026-07-05
**Scope:** Full port of the ALS matrix-factorization workload mirroring the Java/GraphChi
class structure, `small` + `default` validated, **single-threaded**. Multithreading and
`large` size deferred.
**Related:** `docs/superpowers/specs/2026-04-17-c-graphchi-design.md` (the C port, used here
as an algorithm + binary-format reference only).

## 1. Background and Goal

DaCapo's `graphchi` benchmark runs `edu.cmu.graphchi.apps.ALSMatrixFactorization` against the
Netflix Prize ratings dataset using the GraphChi-Java vertex-centric out-of-core graph engine
plus Apache Commons Math for the per-vertex linear algebra. A validated **C port**
(`benchmarks/c-graphchi/`) already exists and is the study's strongest aggregate allocation
result (3.36 GB C vs 10.52 GB Java allocated; same regime).

This document specifies a **C++ port** whose purpose is different from the C port's. Rather than
the C port's split-array, explicit-malloc style, `cpp-graphchi` **mirrors the Java/GraphChi
class structure** (`edu.cmu.graphchi.*` + Commons Math) expressed in **idiomatic C++** — RAII,
smart pointers, value semantics. We port *from the Java design outward*; the C port is consulted
only for algorithm details and the binary shard-format mapping.

### 1.1 What the Java benchmark actually does

(Confirmed in the C-port spec by disassembling `graphchi-0.2.2.jar`.)

- `D = 20` (latent factor dimension; default when DaCapo passes only 2 args)
- `niters = 5` (hardcoded — the `2` / `4` in DaCapo's `cnf` is **nshards**, not iterations)
- `LAMBDA = 0.065`
- `setEnableDeterministicExecution(false)` — the Java engine is intentionally non-deterministic
  across threads.
- Initial factors: `HugeDoubleMatrix.randomize(0.0, 1.0)` using `new java.util.Random()` —
  wall-clock seeded in stock DaCapo.
- Solver: Apache `commons-math` `CholeskyDecompositionImpl` on a fresh 20×20 SPD matrix per
  vertex update.
- Allocations per vertex update: a fresh `BlockRealMatrix(D,D)` and `ArrayRealVector(D)`, both
  released at end of update.
- `checksumMatrices()` is the sole stdout content — it prints `Left%d, Right%d\n`, where the
  `%d` values are **vertex counts** (deterministic, independent of factor values). That two-token
  line is the entire content behind DaCapo's gated stdout digest — which is why the digest is
  matchable regardless of RNG seed.
- Sharding is **not** in the timed region: DaCapo ships pre-built `.adj` / `.intervalsjava` /
  `.vtranslate` / `e4B.*` shard files in `dat/graphchi/`. At run time `createSharder()` finds the
  intervals file, prints `"Found shards -- no need to preprocess"`, and proceeds to engine setup.

DaCapo size args (from `META-INF/cnf/graphchi.cnf`):

| Size | Input | nshards |
|---|---|---|
| `small` | `netflix_mm_10K` (9789 × 8, 10K ratings) | 2 |
| `default` | `netflix_mm_1M` (284808 × 241, 1M ratings) | 2 |
| `large` | `netflix_mm` (480189 × 17770, 99M ratings) | 4 |

### 1.2 Goal

A C++ port that:

1. **Mirrors the Java/GraphChi class structure** (engine, shards, vertex containers, Commons
   Math linear algebra) using idiomatic C++ idioms.
2. **Preserves the per-update and per-sub-interval allocation churn** that makes graphchi
   paper-usable (see §3) — reproducing *what the benchmark allocates*, not JVM object layout.
3. Matches DaCapo's gated stdout digest exactly for `small` and `default`.
4. Cross-validates per-iteration RMSE against the existing C-port goldens under a fixed seed.

This port is **not** a clean isolation of GC cost; it preserves the workload, not the JVM
runtime. That boundary is kept in all notes.

## 2. Why mirror the engine, not just the ALS math

The DaCapo `graphchi` profile is dominated by the sliding-window engine, not the ALS solve:
BAL (array-loads/µsec) ranks 1/20, BGF (getfield/µsec) 3/20, PIN (interpreter sensitivity) tied
1/22. The 20×20 Cholesky solve is small; the dominant cost is shard traversal, sub-interval
batching, and vertex-container construction. An algorithm-only port would measure "ALS in C++"
rather than "the graphchi benchmark in C++." So the C++ port mirrors the engine class hierarchy,
and the allocation model (§3) deliberately reproduces the engine's churn.

## 3. Ownership & allocation-shape model (the crux)

Default to **values + `std::unique_ptr`**; use `std::shared_ptr` only where the Java object graph
genuinely shares ownership (data-block references held by multiple vertices). Never manual
`free` — RAII throughout. The allocation churn is preserved on purpose:

| Where | C++ allocation | Java analogue |
|---|---|---|
| Per shard, at engine startup (untimed) | `HugeDoubleMatrix` factor store + split edge arrays as `std::vector` owned by the engine | `.adj` / `e4B` shard buffers |
| Per sub-interval load (timed) | fresh `std::vector<ChiVertex>` batch constructed and destroyed each interval | `new ChiVertex<>()` per interval + implicit GC teardown |
| Per vertex update (timed) | `RealMatrix XtX(20,20)` + `RealVector Xty(20)` (Eigen-backed → **heap** per update) + a `CholeskyDecomposition`; freed at scope exit | `new BlockRealMatrix(D,D)` + `new ArrayRealVector(D)` + `CholeskyDecompositionImpl` |
| Per iteration | RMSE accumulator | per-task RMSE doubles |

**Fidelity risk to watch:** Eigen `MatrixXd`/`VectorXd` are dynamically (heap) allocated, which
is what preserves the churn. Using Eigen **fixed-size** types (`Matrix<double,20,20>`) would
stack-allocate and destroy the allocation shape — so the port MUST use the dynamic types. This
is asserted by the `--alloc-stats` counters (T1) during validation.

## 4. Java → C++ class mapping

`namespace cpp_graphchi`.

| Java (GraphChi + Commons Math) | C++ |
|---|---|
| `edu.cmu.graphchi.apps.ALSMatrixFactorization` (impl. `GraphChiProgram`) | `ALSMatrixFactorization` — `update(ChiVertex&, GraphChiContext&)` functor |
| `edu.cmu.graphchi.engine.GraphChiEngine` | `GraphChiEngine` — owns shards + vertex data, drives the sliding window |
| `edu.cmu.graphchi.engine.MemoryShard` | `MemoryShard` |
| `edu.cmu.graphchi.engine.SlidingShard` | `SlidingShard` |
| `edu.cmu.graphchi.engine.VertexInterval` | `VertexInterval` |
| `edu.cmu.graphchi.ChiVertex` / `ChiEdge` / `ChiPointer` | `ChiVertex` / `ChiEdge` / `ChiPointer` |
| `HugeDoubleMatrix` (vertex factor store) | `HugeDoubleMatrix` |
| `java.util.Random` | `JavaRandom` — bit-identical LCG, `nextDouble()` matches Java for a given seed |
| Commons Math `BlockRealMatrix` | `RealMatrix` — thin wrapper over Eigen `MatrixXd` |
| Commons Math `ArrayRealVector` | `RealVector` — thin wrapper over Eigen `VectorXd` |
| Commons Math `CholeskyDecompositionImpl` | `CholeskyDecomposition` — wraps Eigen `LLT`/`LDLT` |

The Commons Math wrappers keep the ALS kernel reading like the Java benchmark (`new RealMatrix`,
`solve(...)`) while delegating the numerics to Eigen.

## 5. Threading

**Single-threaded only** in this scope. The engine iterates sub-intervals and vertices
sequentially. This diverges from Java's parallel executor (chunked tasks over each interval) and
understates concurrent allocator pressure — documented explicitly as a caveat in `FIDELITY.md`.
Validation goldens are `-t 1` anyway, so correctness gates are unaffected. A `ThreadPool` class
mirroring Java's `ExecutorService` is a deferred follow-up.

## 6. Data loader (idiomatic C++)

Reimplement the pre-sharded binary reader in idiomatic C++, mirroring GraphChi's
`ChiFilenames` / shard-reader classes:

- RAII file handles; a thin zlib wrapper for `.e4B` compressed edge-data block decode.
- `std::vector`-backed shard arrays (split adjacency + edge-data + CSR source offsets).
- Parse `.intervalsjava` to reconstruct `VertexInterval`s.

Loading runs **outside** the timed region (matching Java's "Found shards — no need to
preprocess"), so its allocation style does not perturb the measurement. Reachable-hot-set only:
paths not exercised by `small`/`default` may be stubbed if validation proves them unreachable.

## 7. Library reuse

- **Eigen** (header-only, vendored under `cpp-graphchi/upstream/eigen/`) backs the per-update
  matrices/vectors and the Cholesky solve. Chosen over Boost uBLAS for its built-in `LLT`/`LDLT`
  (direct analogue of `CholeskyDecomposition`) and zero build friction. Dynamic (`MatrixXd`)
  types only — see §3 fidelity risk.
- **zlib** for `.e4B` block decode (already a system dependency used elsewhere in the tree).
- **`cpp-common`**: `bench_driver.hpp` (`bench::parse_args` — CLI convention), `alloc_track.hpp`
  (T1), `mallinfo_check.hpp` (T3). Do not reinvent these.

## 8. CLI

Native convention via `bench::parse_args`: `-s small|default`, `-t 1`, `-n <iters>`,
`--alloc-stats`, `-h`. Additional flags mirroring the C port where useful: `--seed N`
(default 42), `--dataset PATH`, `--nshards N`, `--dump-rmse FILE`. On `--alloc-stats`, set
`track_allocs = 1` and print the T1 stats + T1↔T3 agreement at shutdown, mirroring
`cpp-luindex`/`cpp-sunflow`.

## 9. Validation gates (before any timing)

Design validation before performance work. All gates run at `seed=42, -t 1`.

1. **DaCapo stdout digest** — byte-exact vs the official digests:
   - small: `6a08dea2a5b755413590be90c078c46371a918ba`
   - default: `126f6aeacab78c149301e53aad35bd5bfead5686`
2. **RMSE cross-check** — per-iteration RMSE matches `c-graphchi/golden/rmse_small.txt` and
   `c-graphchi/golden/rmse_default.txt` within a tight relative tolerance (target 1e-6; loosen
   only with justification). This is an **independent-implementation agreement** check between
   the C and C++ ports under the same seed and algorithm — a stronger gate than self-generated
   goldens.
3. **RNG unit test** — `JavaRandom(42)` first 100 `nextDouble()` values match
   `c-graphchi/golden/java_random_seed42.txt`.
4. **Self-determinism** — repeated `seed=42` runs produce byte-identical output/factors.
5. **Sanity** — RMSE strictly decreases iteration-over-iteration; final RMSE in `[0.5, 2.0]`.
6. **Loader/parser unit tests** — counts/checksums on `fixtures/tiny.mm` (or the shared tiny
   shard fixture), asserting shard sizes and interval boundaries.
7. **Allocation-shape counters** — `--alloc-stats` shows per-update heap allocations scaling
   with vertex-update count (asserts §3's dynamic-matrix requirement).

Record status and exact reproduction commands in `cpp-graphchi/FIDELITY.md`. Save diffs under
`test_outputs/` where practical. `small` is the development gate; `default` is required before
the port is called paper-usable. Do not trust timing until gates pass or a remaining mismatch is
explicitly documented.

## 10. Deliverables & layout

```
benchmarks/cpp-graphchi/
├── JAVA_ANALYSIS.md         # Java workload audit (entry point, libs, sizes, stages, hidden shape)
├── FIDELITY.md              # validation status + reproduction commands + caveats (single-thread)
├── CMakeLists.txt           # wired into the guarded tree
├── main.cpp                 # CLI via bench::parse_args, run loop, alloc-tracking glue
├── als_matrix_factorization.{hpp,cpp}   # ALSMatrixFactorization update functor + RMSE
├── graph_chi_engine.{hpp,cpp}           # GraphChiEngine sliding-window driver
├── memory_shard.{hpp,cpp}               # MemoryShard
├── sliding_shard.{hpp,cpp}              # SlidingShard
├── vertex_interval.{hpp,cpp}            # VertexInterval
├── chi_vertex.{hpp,cpp}                 # ChiVertex / ChiEdge / ChiPointer
├── huge_double_matrix.{hpp,cpp}         # vertex factor store
├── java_random.{hpp,cpp}                # java.util.Random-compatible LCG
├── linalg.{hpp,cpp}                     # RealMatrix / RealVector / CholeskyDecomposition (Eigen wrappers)
├── shard_loader.{hpp,cpp}               # pre-sharded binary reader (RAII, zlib)
├── upstream/eigen/                      # vendored Eigen headers
├── fixtures/                            # tiny shard/mm fixture for unit tests
├── test_*_main.cpp                      # per-module unit tests
└── test_cpp_graphchi_equivalence.py     # small + default equivalence via root conftest.py
```

Use the fill-in template in `How_to_Convert_benchmark.md` for `JAVA_ANALYSIS.md` / `FIDELITY.md`.

## 11. Deferred (out of scope)

- Multithreading (`ThreadPool` mirroring Java's `ExecutorService`).
- `large` size (99M ratings).
- On-the-fly sharding from `.mm` inside the timed region.
- Allocator/opt variants beyond the default build (add once gates pass).
