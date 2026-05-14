# c-graphchi: C Port of DaCapo's `graphchi` Benchmark — Design

**Status:** Draft
**Date:** 2026-04-17
**Scope:** Phase 0 (scaffolding) + Phase 1 (engine, ALS kernel, threading, `small` + `default` validated). Phase 2 (`large` size, on-the-fly sharding from `.mm` inside the timed region, async-prefetch hardening) deferred.

## 1. Background and Goal

DaCapo's `graphchi` benchmark runs `edu.cmu.graphchi.apps.ALSMatrixFactorization` against the Netflix Prize ratings dataset using the GraphChi-Java vertex-centric out-of-core graph engine. This document specifies a C port that serves as the explicit memory management baseline for the Hertz & Berger replication study, sitting alongside `c-h2`, `c-lusearch`, `c-sunflow`, `c-xalan`, `c-luindex`, `c-fop`, `c-avrora`, `c-pmd`, and `c-zxing`.

### 1.1 What the Java benchmark actually does

Confirmed by disassembling `dacapo-23.11-MR2-chopin/jar/graphchi/graphchi-0.2.2.jar`:

- `D = 20` (latent factor dimension; default when DaCapo passes only 2 args)
- `niters = 5` (hardcoded — the `2` / `4` in DaCapo's `cnf` is **nshards**, not iterations)
- `LAMBDA = 0.065`
- `setEnableDeterministicExecution(false)` — the Java engine is intentionally non-deterministic across threads
- Initial factors: `HugeDoubleMatrix.randomize(0.0, 1.0)` using `new java.util.Random()` — wall-clock seeded
- Solver: Apache `commons-math` `CholeskyDecompositionImpl` on a fresh 20×20 SPD matrix per vertex update
- Allocations per vertex update: a fresh `BlockRealMatrix(D,D)` and `ArrayRealVector(D)`, both freed at end of update
- `checksumMatrices()` is the sole stdout content — it prints `Left%d, Right%d\n`. That two-token line is the entire content behind DaCapo's gated stdout digest.
- Sharding is **not** in the timed region: DaCapo ships pre-built `.adj` / `.intervalsjava` / `.vtranslate` / `e4B.*` shard files in `dat/graphchi/`. At benchmark run time `createSharder()` checks for the intervals file, prints `"Found shards -- no need to preprocess"`, and proceeds to engine setup. The `cnf` description states this explicitly: *"sharding is IO intensive, so is excluded from this workload."*

DaCapo size args (from `META-INF/cnf/graphchi.cnf`):

| Size | Input | nshards |
|---|---|---|
| `small` | `netflix_mm_10K` (9789 × 8, 10K ratings) | 2 |
| `default` | `netflix_mm_1M` (284808 × 241, 1M ratings) | 2 |
| `large` | `netflix_mm` (480189 × 17770, 99M ratings) | 4 |

### 1.2 Goal

A C port that:

1. Faithfully reproduces the GraphChi-Java sliding-window engine's allocation behavior — not just the ALS math. (See §2 for the rationale.)
2. Validates against a fixed-seed Java reference run on per-iteration RMSE.
3. Matches DaCapo's gated stdout digest exactly.
4. Ships with `small` and `default` sizes working in Phase 1.

## 2. Why Engine Fidelity, Not Just Algorithmic

Most prior C ports in this repo (c-h2, c-lusearch) chose algorithmic fidelity over engine fidelity. The GraphChi DaCapo profile justifies a different choice here:

- **BAL** (array-loads / μsec) = 2204 → rank **1/20** in DaCapo. That is edge/vertex array traversal — the engine's hot loop, not the ALS math.
- **BGF** (getfield / μsec) = 9217 → rank 3/20. Field walking on engine objects.
- **PIN** (interpreter sensitivity) = 323 → tied **1/22**. JIT inlining of engine code dominates.
- **AOA** (avg object size) = 110 B → matches vertex containers and edge buffers, not algorithm state.

The ALS math itself — a 20×20 dense Cholesky solve per vertex — is small stack-friendly work. The dominant runtime cost in DaCapo is the engine's sliding-window machinery: shard loading, sub-interval batching, vertex-container construction, edge prefetch. An algorithm-only port would measure "ALS in C" rather than "the graphchi DaCapo benchmark in C." For an explicit-MM baseline to be meaningful, the C port must exercise the same kind of work — which means porting the engine, not just the algorithm.

## 3. Scope

### Phase 0 — scaffolding
- `Makefile`, `CMakeLists.txt` (consistent with shared `cmake/`)
- CLI parsing (`-s`, `-t`, `-n`, `--seed`, `--alloc-stats`, `--write-factors`, `--dump-rmse`)
- `alloc_track.{h,c}` (shared with other c-* ports)
- `setup-data` target (symlinks into `dat/graphchi/`)
- Empty stub binary that responds to `--help` and exits

### Phase 1 — engine + ALS, `small` + `default` validated
- Matrix Market loader (`mm_loader`)
- In-memory FastSharder equivalent (`sharder`) — runs **outside** the timed region
- Memory shard with split adjacency / edge-data arrays (`shard`)
- Sliding-window engine with sub-interval batching and async edge-data prefetch (`engine`)
- ALS update kernel with per-update `XtX` / `Xty` malloc/free (`als`)
- Vendored 20×20 Cholesky (`cholesky`)
- Java-compatible `java.util.Random` (`rng`)
- Pthread pool with chunked work-stealing (`thread_pool`)
- Reference Java patched jar that pins seed=42 and dumps RMSE (`reference-java/`)
- Golden RMSE files for `small` and `default`
- Equivalence test in `perf_harness/tests/test_graphchi_equivalence.py`
- Allocator variants: glibc, mimalloc, jemalloc

### Phase 2 — deferred
- `large` size (99M ratings)
- On-the-fly sharding from `.mm` inside the timed region (alternative methodology)
- Hardened async prefetch behavior (back-pressure, multi-shard look-ahead)

## 4. Architecture

### 4.1 Component map

```
c-graphchi/
├── graphchi.{h,c}          # Main: CLI, top-level run loop, alloc-tracking glue
├── mm_loader.{h,c}         # Matrix Market parser (netflix_mm format)
├── sharder.{h,c}           # In-memory re-shard: .mm → CSR shards by dst-interval
├── shard.{h,c}             # Memory shard: split adj/edata arrays, CSR src offsets
├── engine.{h,c}            # Sliding-window engine, sub-intervals, async prefetch
├── als.{h,c}               # ALS update kernel, RMSE accumulator
├── cholesky.{h,c}          # Vendored 20×20 Cholesky decompose + back-solve
├── thread_pool.{h,c}       # pthread pool + chunked work-stealing cursor
├── rng.{h,c}               # Java-compatible java.util.Random LCG
├── alloc_track.{h,c}       # Shared TRACKED_MALLOC / TRACKED_FREE
├── reference-java/
│   ├── PatchedALS.java     # Pins seed=42, dumps per-iter RMSE
│   ├── build.sh            # Rebuilds graphchi-0.2.2.jar with patched class
│   └── gen_goldens.sh      # One-shot: produces golden/rmse_*.txt
├── golden/
│   ├── rmse_small.txt
│   ├── rmse_default.txt
│   ├── stdout_digest_small.txt    # DaCapo's official digest content
│   ├── stdout_digest_default.txt
│   └── java_random_seed42.txt     # First 100 nextDouble() values for RNG test
├── fixtures/
│   └── tiny.mm             # 50-edge bipartite for unit tests
├── test_*_main.c           # Unit tests (8 binaries)
├── benchmark.sh            # Head-to-head C vs Java DaCapo
├── Makefile
└── CMakeLists.txt
```

### 4.2 Module boundaries

Each module is independently testable with a `test_<module>_main.c`:

- `mm_loader` → input: file path; output: streaming `(src, dst, weight)` iterator. Does **not** materialize the full edge list.
- `sharder` → input: edge stream + nshards; output: array of `Shard`. Two-pass: degree count + write-and-sort.
- `shard` → owns split arrays `int32_t *src; int32_t *dst; float *weight; int64_t *src_offsets;` plus interval metadata.
- `engine` → owns sliding-window iteration. Calls `als_update(vertex, ctx)` per vertex.
- `als` → owns `vertex_factors[N][D]` matrix + per-update kernel. Atomic `rmse_sq_sum` across threads.
- `thread_pool` → owns the chunked atomic cursor; threads call `next_chunk(out_lo, out_hi)`.
- `cholesky` → pure functions, no state.
- `rng` → seedable LCG matching `java.util.Random`. With seed=42, produces bit-identical doubles to Java's `new Random(42).nextDouble()`.

### 4.3 Faithful-to-Java allocation behavior

| Where | What | Java analogue |
|---|---|---|
| Per shard, at engine startup | 3 allocs: `src[]`, `dst[]`, `weight[]` arrays | `.adj` and `e4B` file mmaps |
| Per sub-interval load | `ChiVertex[batch_size]` + per-vertex `ChiEdge[]` | `new ChiVertex<>()` + `new ChiEdge[]` |
| Per vertex update | `malloc(D*D*sizeof(double))` + `malloc(D*sizeof(double))`, both freed at end | `new BlockRealMatrix(D,D)` + `new ArrayRealVector(D)` |
| Per sub-interval, after compute | free vertex containers | implicit GC of stale `ChiVertex` |
| Per iteration | per-thread RMSE accumulators | per-task RMSE doubles |

The async prefetch thread allocates the *next* sub-interval's vertex containers while the *current* sub-interval is being computed, mirroring Java's overlapped allocation pattern.

## 5. Data Flow

### 5.1 Startup (untimed)

```
parse CLI → resolve dataset path from -s {small,default,large}
mm_loader.open(path) → header (NL rows, NR cols, NNZ edges)
sharder.shard(mm_stream, nshards):
    pass 1: degree count per dst vertex
    pass 2: write edges into per-shard buffers, then sort each shard by (src, dst)
    output: Shard[nshards] in memory
als.init_factors(N=NL+NR, D=20, seed=user-specified or 42):
    malloc factors[N*D] (contiguous double[], row-major: factors[v*D + d])
    seed JavaRandom with `seed`
    for v in 0..N-1:                # outer loop over vertices, matches Java's HugeDoubleMatrix.randomize
        for d in 0..D-1:            # inner loop over dims
            factors[v*D + d] = rng_next_double()
```

### 5.2 Per iteration (alloc-tracked)

```
for iter in 0..4:
    for interval in 0..nshards-1:
        for sub_interval in interval.sub_intervals:
            engine.load_sub_interval(sub_interval):
                # Memory shard: this interval's own shard holds edges with dst in [vid_lo, vid_hi]
                for each edge in shards[interval] with dst in sub_interval:
                    append to chi_vertex[edge.dst - sub_lo].in_edges
                # Sliding window: scan other shards for edges with src in [vid_lo, vid_hi]
                for each shard s ≠ interval:
                    binary-search for first edge with src >= sub_lo
                    iterate while src <= sub_hi:
                        append to chi_vertex[edge.src - sub_lo].out_edges

            thread_pool.run_chunked(sub_interval, chunk=64, worker=als_update)

            engine.commit_sub_interval(sub_interval):
                free chi_vertex containers
        # Async prefetch may have already begun loading the next sub-interval

if iter == niters - 1:
    rmse = sqrt(sum(rmse_local) / num_edges)
    if --dump-rmse: write all per-iter RMSEs to TSV

printf("Left%d, Right%d\n", NL, NR)   # matches DaCapo digest
```

### 5.3 Edge commits

The Java engine has `modifiesInedges(boolean)` and `modifiesOutedges(boolean)` flags. ALS sets both to `false` (it writes vertex factors, never edge values), and Java's engine consequently skips its commit-back phase. The C port does the same — shards are read-only after `sharder.shard()`.

### 5.4 Output

| File | When | Purpose |
|---|---|---|
| stdout `Left%d, Right%d\n` | always | DaCapo gated digest content |
| `scratch/als_U.mm` | with `--write-factors` | left factor matrix (Matrix Market array) |
| `scratch/als_M.mm` | with `--write-factors` | right factor matrix |
| `scratch/als_rmse.tsv` | with `--dump-rmse` | per-iteration RMSE for golden regen |

## 6. Engine Internals

### 6.1 Shard layout

```c
typedef struct {
    int32_t  vid_lo, vid_hi;        // dst-interval owned by this shard
    int64_t  num_edges;
    int32_t *src;                    // length num_edges, mirrors Java .adj file
    int32_t *dst;                    // length num_edges, mirrors Java .adj file
    float   *weight;                 // length num_edges, mirrors Java e4B file
    int64_t *src_offsets;            // length (max_src - min_src + 2), CSR-style
} Shard;
```

Three separate arrays per shard (not one fused `Edge` struct) so the in-memory layout mirrors Java's separate `.adj` and `.e4B` files. This affects allocation count per shard and cache-line behavior of the sliding-window scan.

### 6.2 Sub-interval batching

Each interval is split into sub-intervals of approximately 1M edges (default; configurable). Java GraphChi computes sub-interval boundaries based on a memory budget; we use a fixed edge-count target since memory is not the constraint here. Within each sub-interval:

1. Allocate `ChiVertex[sub_size]` + per-vertex `ChiEdge[]` (sized by counted in/out degrees).
2. Walk the memory shard and the sliding window of every other shard, populating in/out edge lists.
3. Run parallel ALS updates over all vertices in the sub-interval.
4. Free the vertex containers.

### 6.3 Async prefetch

A dedicated prefetch thread (separate from the worker pool, like Java's `ExecutorService` background loader) builds the *next* sub-interval's `ChiVertex[]` while the *current* sub-interval is being computed. Synchronization via a single semaphore: the main thread waits on `prefetch_ready` before consuming, then signals `prefetch_can_advance` after `commit_sub_interval`.

Double-buffered: at any time, at most one current and one prefetched sub-interval are alive. Memory bound is therefore 2× a single sub-interval's vertex-container set.

### 6.4 Bipartite ID layout

After sharding, vertex IDs `[0, NL)` are user vertices and `[NL, NL+NR)` are movie vertices. Each rating `(u, m, r)` (1-indexed in the `.mm` file) becomes an undirected edge `(u-1, NL+m-1)` with weight `r`. This is the standard GraphChi bipartite layout for MATRIXMARKET input — to be confirmed against `FastSharder.MATRIXMARKET` source/bytecode in Phase 1, since the layout choice affects how `numLeft` / `numRight` are recovered for the digest line. If FastSharder uses a different ID assignment, the C port will follow whatever it does, and the digest gate will catch any mismatch immediately (it depends on `NL`/`NR`).

## 7. Threading and ALS Kernel

### 7.1 Chunked work-stealing

```c
typedef struct {
    _Atomic int64_t cursor;
    int64_t lo, hi;
    int     chunk_size;        // 64 by default
} WorkRange;

void* worker(void* arg) {
    WorkRange *w = arg;
    int64_t my_lo;
    while ((my_lo = atomic_fetch_add(&w->cursor, w->chunk_size)) < w->hi) {
        int64_t my_hi = MIN(my_lo + w->chunk_size, w->hi);
        for (int64_t v = my_lo; v < my_hi; v++)
            als_update(vertex[v], ctx);
    }
    return NULL;
}
```

`nthreads` defaults to `sysconf(_SC_NPROCESSORS_ONLN)` (matches DaCapo `per_cpu`); settable via `-t N`. The async prefetch thread is *additional* (not counted in `-t`).

### 7.2 ALS update kernel

```c
void als_update(ChiVertex *v, ALSCtx *ctx) {
    int e_count = v->num_in_edges + v->num_out_edges;
    if (e_count == 0) return;

    double *XtX = TRACKED_MALLOC(D * D * sizeof(double));
    double *Xty = TRACKED_MALLOC(D * sizeof(double));
    memset(XtX, 0, D*D*sizeof(double));
    memset(Xty, 0, D*sizeof(double));

    for (int e = 0; e < e_count; e++) {
        ChiEdge *edge = &v->edges[e];
        double *neighbor = &ctx->factors[edge->neighbor_id * D];
        float rating = edge->weight;

        for (int i = 0; i < D; i++)
            for (int j = 0; j < D; j++)
                XtX[i*D + j] += neighbor[i] * neighbor[j];

        for (int i = 0; i < D; i++)
            Xty[i] += rating * neighbor[i];
    }

    // Tikhonov regularization: XtX += LAMBDA * e_count * I
    double reg = LAMBDA * e_count;
    for (int i = 0; i < D; i++) XtX[i*D + i] += reg;

    if (cholesky_decompose(XtX, D) == 0) {
        cholesky_solve(XtX, Xty, D);
        memcpy(&ctx->factors[v->id * D], Xty, D * sizeof(double));
    } else {
        // Mirrors Java's "Matrix was not positive definite" warning — log to stderr,
        // leave the existing factor row untouched. Counted in als_npd_count for sanity reporting.
        atomic_fetch_add(&ctx->npd_count, 1);
    }

    if (ctx->is_last_iter) {
        for (int e = 0; e < e_count; e++) {
            double pred = dot(&ctx->factors[v->id*D],
                              &ctx->factors[v->edges[e].neighbor_id*D], D);
            double err = pred - v->edges[e].weight;
            atomic_fetch_add_double(&ctx->rmse_sq_sum, err*err);
        }
    }

    TRACKED_FREE(XtX);
    TRACKED_FREE(Xty);
}
```

`LAMBDA * e_count` matches Java's `nnz`-weighted regularization (verified from bytecode).

### 7.3 Java-compatible RNG

```c
typedef struct { uint64_t state; } JavaRandom;

void rng_seed(JavaRandom *r, int64_t seed) {
    r->state = ((uint64_t)seed ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1);
}

uint32_t rng_next_bits(JavaRandom *r, int bits) {
    r->state = (r->state * 0x5DEECE66DULL + 0xBULL) & ((1ULL << 48) - 1);
    return (uint32_t)(r->state >> (48 - bits));
}

double rng_next_double(JavaRandom *r) {
    uint64_t hi = (uint64_t)rng_next_bits(r, 26) << 27;
    uint64_t lo = rng_next_bits(r, 27);
    return (hi | lo) / (double)(1ULL << 53);
}
```

With seed=42, this produces bit-identical doubles to Java's `new Random(42).nextDouble()`. Validated by `test_rng_main` against committed `golden/java_random_seed42.txt`.

## 8. Validation

### 8.1 Four gates

1. **DaCapo digest gate.** Run `./graphchi -s {small,default}`, capture stdout, SHA-1 it, compare against the official DaCapo digest (`0x6a08dea2a5b755413590be90c078c46371a918ba` for small; `0x126f6aeacab78c149301e53aad35bd5bfead5686` for default). Validates that we loaded the graph with correct dimensions; no numerical signal.

2. **RMSE convergence gate.** Run `./graphchi -s small --seed 42 --dump-rmse scratch/rmse.tsv`, compare each iteration's RMSE against `golden/rmse_small.txt` within 1e-3 relative tolerance. Same for `default`.

3. **Self-determinism gate.** Run `./graphchi -s small --seed 42 -t 1 --write-factors scratch/U.mm scratch/M.mm` twice, byte-compare both outputs.

4. **Sanity gate.** Assert RMSE strictly decreases iter-over-iter; final RMSE in `[0.5, 2.0]`.

### 8.2 Reference Java run

`reference-java/PatchedALS.java` (~50 LOC) is a small wrapper that:

- Substitutes a fixed-seed `Random` instance into `HugeDoubleMatrix` via reflection on the private `data` field, then writes deterministic values into the matrix using the same row-major / dim-inner ordering as `randomize`. Avoids modifying `HugeDoubleMatrix.class` itself.
- Adds an RMSE-per-iteration computation step. ALSMatrixFactorization only computes RMSE in the last iteration (gated by `isLastIteration()`); the patch enables RMSE accumulation in *every* iteration so per-iter RMSE is observable.
- Writes per-iteration RMSEs to stderr, one per line, format `iter=%d rmse=%.10g\n`.

`build.sh` extracts `graphchi-0.2.2.jar`, compiles `PatchedALS.java` against the extracted classes, and rebuilds the jar with the patched class replacing the original. `gen_goldens.sh` runs the patched jar on each size and captures `golden/rmse_*.txt`. These are committed once, not regenerated by CI.

### 8.3 Equivalence test

`perf_harness/tests/test_graphchi_equivalence.py` mirrors `test_xalan_equivalence.py` / `test_h2_equivalence.py`:

- Skip if patched-Java jar absent (build optional)
- For `small` (always) and `default` (when fast-mode disabled):
  - Run patched Java reference, capture RMSE per iter
  - Run C port with `--seed 42 --dump-rmse`
  - Assert DaCapo stdout digest matches exactly
  - Assert per-iter RMSE within 1e-3 relative
  - Assert final RMSE within 1e-2 relative

### 8.4 Unit tests

| Binary | Coverage |
|---|---|
| `test_mm_loader_main` | parse `tiny.mm`, validate header + edges, reject malformed input |
| `test_sharder_main` | re-shard `tiny.mm` into K=1, K=2, K=3; verify edge count, sorted invariants, interval coverage |
| `test_shard_main` | CSR walks: `src_offsets` consistency, sub-interval binary-search range queries |
| `test_cholesky_main` | round-trip on hand-picked SPD 20×20; non-PSD detection; numpy-generated golden comparison |
| `test_rng_main` | bit-identical match: seed=42 first 100 `nextDouble()` values vs Java capture |
| `test_als_update_main` | one-vertex hand-computed: 3 edges with known neighbor factors → assert XtX, Xty, factor solve match Python reference within 1e-12 |
| `test_engine_main` | full pipeline on `fixtures/tiny.mm` (50 edges, 5 left × 4 right, 2 shards) → final factor matrix matches `fixtures/tiny_factors_seed42.txt` (committed, regenerated by `fixtures/gen_tiny_reference.py` — a 30-line numpy ALS implementation) within 1e-9 |
| `test_thread_pool_main` | chunked work-stealing correctness: counters, barrier, no double-claim |

Total: 8 binaries, target 80–120 assertions.

## 9. Build, CLI, Distribution

### 9.1 CLI

```
./graphchi [-s small|default|large] [-t N] [-n iters]
           [--seed N] [--alloc-stats]
           [--write-factors PREFIX] [--dump-rmse FILE]
           [--help]
```

Defaults: `-s small`, `-t sysconf(_SC_NPROCESSORS_ONLN)`, `-n 1`, `--seed 42`.

### 9.2 Makefile targets

Standard `c-*` conventions:

```
make                 # build graphchi binary + tests
make test            # run all unit tests
make test-validation # run all four validation gates against golden files
make allocator-variants  # builds graphchi_mimalloc, graphchi_jemalloc
make setup-data      # symlink dat/graphchi/ data
make clean
```

### 9.3 Allocator variants

`pkg-config`-driven detection of mimalloc and jemalloc. Builds parallel binaries `graphchi_mimalloc`, `graphchi_jemalloc` linked against each. `--alloc-stats` reports counts/bytes from the timed region (post-sharding).

## 10. Known Divergences from Java

These are *intentional* and documented in the README:

1. **Wall-clock seeded RNG.** Java DaCapo uses `new Random()` for initial factors; we use `new Random(42)` (or `--seed N`) for reproducibility. DaCapo's digest doesn't depend on factor values, so this doesn't break the digest gate.
2. **Async prefetch is in-memory only.** Java's prefetch hides disk I/O latency; ours just hides container-construction latency. Allocation shape matches; wall-clock effect is smaller in C.
3. **`large` size deferred.** Phase 2.
4. **No on-the-fly sharding from `.mm` inside the timed region.** This is the alternative methodology where sharding is *included* in the timed region. Phase 2.

## 11. Phase Boundaries

| Phase | Deliverable | LOC estimate |
|---|---|---|
| Phase 0 | Scaffolding, CLI, alloc tracking, empty stub binary | ~400 |
| Phase 1 | Engine, ALS, threading, RNG, Cholesky, validation harness, `small` + `default` validated | ~3500 |
| Phase 2 (deferred) | `large` size, on-the-fly sharding methodology, prefetch hardening | ~800 |

Total in-scope (Phase 0 + Phase 1): ~3900 LOC, roughly 2× the size of c-h2 (1730) or c-fop Phase 1 (2277). The increase over those is concentrated in the engine machinery (sliding window, sub-interval batching, async prefetch) — not the algorithm.
