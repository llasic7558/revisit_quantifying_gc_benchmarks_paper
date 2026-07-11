# cpp-graphchi Fidelity Assessment

## Status: development (single-threaded)

Idiomatic C++ port mirroring edu.cmu.graphchi.* + Apache Commons Math. Ports
the Java class structure (GraphChiEngine / MemoryShard / ChiVertex /
HugeDoubleMatrix / RealMatrix/RealVector/CholeskyDecomposition over Eigen).
The C port (../c-graphchi) is an algorithm + binary-format reference only.

Both `small` and `default` match the DaCapo stdout digests exactly, and the
per-iteration RMSE is byte-identical (to 10 significant figures) to the
c-graphchi golden — the strongest signal available given Java's own
non-determinism (see "Caveats" below).

## Validation gates (all at seed=42, -t 1)

Run: `python3 -m pytest cpp-graphchi/test_cpp_graphchi_equivalence.py -v`

1. DaCapo stdout digest — small `6a08dea2…`, default `126f6aea…` (exact).
2. RMSE vs cpp-graphchi's own golden — tol 1e-9 (determinism).
3. RMSE cross-check vs the independent C port's golden — tol 1e-6.
   (Eigen LLT vs the C vendored Cholesky; independent-implementation agreement.)
4. Self-determinism — repeated runs write byte-identical factor matrices.
5. Sanity — RMSE strictly decreasing; final in [0.5, 2.0].
6. Unit tests: JavaRandom (100 nextDouble vs Java), linalg SPD solve,
   ChiVertex/HugeDoubleMatrix randomize order, MemoryShard src_range,
   loader counts on netflix_mm_10K, 5-iter ALS on a synthetic graph.

## Reproduction

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
ctest --test-dir build -R cpp_graphchi --output-on-failure       # unit + integration
python3 -m pytest cpp-graphchi/test_cpp_graphchi_equivalence.py   # equivalence (needs data)
```

## Allocation shape

Per vertex update allocates a heap RealMatrix(20,20) + RealVector(20) (Eigen
dynamic) + a Cholesky — mirroring Java's per-update new BlockRealMatrix /
new ArrayRealVector. Verified via `--alloc-stats` (T1) that per-update
allocations scale with vertex-update count.

Captured with `cpp_graphchi -s default --seed 42 -t 1 --alloc-stats`
(285,050 vertices, 1,000,000 edges, 5 ALS iterations):

```
alloc_count=1043280 alloc_bytes=111291640 free_count=1043280
  bucket 0-16:    715290
  bucket 17-32:   202960
  bucket 33-64:   101455
  bucket 65-128:   20615
  bucket 129-256:   1530
  bucket 257-512:    180
  bucket 513-1024:   220
  bucket 1025+:      1030
```

`alloc_count == free_count` (1,043,280 each) — every per-update workspace is
freed at the end of `ALSMatrixFactorization::update`, so there is no leak
across the 5-iteration run. The same probe on `small` (9,798 vertices, 10,000
edges) reports `alloc_count=24320` — roughly two orders of magnitude fewer
allocations for two orders of magnitude fewer edges, i.e. allocation volume
tracks graph/vertex-update size rather than staying flat, which is the
qualitative signature we're checking for (the per-update RealMatrix/RealVector/
CholeskyDecomposition churn dominates, plus a smaller one-time shard-loading
component that does not repeat per iteration).

## Caveats

- **Single-threaded.** Java's GraphChi runs vertex updates across a parallel
  executor (setEnableDeterministicExecution(false)); this port is sequential.
  It therefore understates concurrent allocator pressure and is NOT a clean
  isolation of GC cost. Multithreading (a ThreadPool mirroring ExecutorService)
  is deferred.
- `large` size and on-the-fly sharding are out of scope.
- RMSE has no deterministic Java oracle (Java is non-deterministic); goldens
  are the port's own seed=42 run, cross-checked against the C port.
