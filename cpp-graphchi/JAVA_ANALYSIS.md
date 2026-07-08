# graphchi — Java Workload Analysis (for cpp-graphchi)

**Entry point:** `edu.cmu.graphchi.apps.ALSMatrixFactorization` (DaCapo `graphchi`).
**Upstream:** GraphChi-Java 0.2.2 + Apache Commons Math (`org.apache.commons.math.*`).

## Constants (disassembled from graphchi-0.2.2.jar)
- `D = 20`, `LAMBDA = 0.065`, `niters = 5`.
- `setEnableDeterministicExecution(false)` — Java is non-deterministic across threads.
- Initial factors: `HugeDoubleMatrix.randomize(0,1)` via `new java.util.Random()` (wall-clock seeded upstream; we pin seed 42).

## Sizes (META-INF/cnf/graphchi.cnf)
| size | input | nshards |
|---|---|---|
| small | netflix_mm_10K (9789×8, 10K ratings) | 2 |
| default | netflix_mm_1M (284808×241, 1M ratings) | 2 |
| large | netflix_mm (99M ratings) | 4 (out of scope) |

## Stages
1. `createSharder()` finds pre-built shards → prints `Found shards -- no need to preprocess` (sharding excluded from timed region).
2. Init latent factors (untimed).
3. 5 ALS iterations over the sliding-window engine (timed).
4. `checksumMatrices()` → prints `Left <NL>, Right <NR>` (vertex counts — deterministic; the digest surface).

## Hidden workload shape
- Per vertex update: `new BlockRealMatrix(20,20)` + `new ArrayRealVector(20)` + `CholeskyDecompositionImpl` → per-update heap churn (the crux; see design §3).
- Per sub-interval: fresh `ChiVertex[]` + per-vertex `ChiEdge[]`.
- Engine dominates runtime (BAL rank 1/20, BGF 3/20), not the ALS math.

## Binary shard format (from c-graphchi/chi_binary.c)
- `<base>.matrixinfo` — text `NL NR NNZ`.
- `<base>.<nshards>.intervalsjava` — one last-vid (inclusive) per shard.
- `<base>.edata_java.<k>_<nshards>.adj` — varint adjacency (see Task 6).
- `<base>.edata_java.e4B.<k>_<nshards>.Z._blockdir_4194304/<n>` — zlib blocks of 4-byte LE floats.
- `<base>.edata_java.e4B.<k>_<nshards>.size` — uncompressed byte count.

## Reference command (Java, non-deterministic — not an RMSE oracle)
`java -jar dacapo-23.11-MR2-chopin.jar graphchi -s small`
