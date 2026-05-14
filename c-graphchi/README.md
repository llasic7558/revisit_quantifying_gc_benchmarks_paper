# c-graphchi

C port of DaCapo's `graphchi` benchmark — ALS matrix factorization on Netflix
Prize ratings, ported from `edu.cmu.graphchi.apps.ALSMatrixFactorization`. The
port is engine-faithful: it reads GraphChi-Java's pre-sharded binary format
(`.adj` + `.e4B` zlib-compressed blocks + `.intervalsjava`) directly, then
reproduces the sliding-window iteration machinery (split-array memory shards,
sub-interval batching, async edge-data prefetch, chunked work-stealing across
pthreads).

See `docs/superpowers/specs/2026-04-17-c-graphchi-design.md` for the full
design and `docs/superpowers/plans/2026-04-17-c-graphchi-phase0-phase1.md`
for the Phase 0 + Phase 1 execution record.

## Quick start

```bash
make
make setup-data         # symlink ../dacapo-23.11-MR2-chopin/dat/graphchi/*
make test               # 8 unit tests
make test-validation    # full validation suite (digest + RMSE + determinism)
./graphchi -s small --alloc-stats
```

## CLI

| Flag | Default | Purpose |
|---|---|---|
| `-s, --size {small\|default\|large}` | `small` | DaCapo size preset |
| `-t, --threads N` | `nproc` | worker thread count |
| `-n, --iterations N` | 1 | DaCapo invocation count |
| `--seed N` | 42 | RNG seed for initial factors |
| `--alloc-stats` | off | enable per-iteration allocation tracking |
| `--write-factors PFX` | off | write factor matrices to `PFX_U.mm` and `PFX_M.mm` |
| `--dump-rmse FILE` | off | write per-iter RMSE TSV |
| `--dataset PATH` | auto | override dataset path (e.g. for tiny.mm) |
| `--nshards N` | auto | override shard count |

## Validation

Four gates, all run by `make test-validation`:

1. **DaCapo stdout digest** — exact match against the official digests in
   `META-INF/cnf/graphchi.cnf`:
   - small: `6a08dea2a5b755413590be90c078c46371a918ba`
   - default: `126f6aeacab78c149301e53aad35bd5bfead5686`

2. **RMSE convergence** — per-iteration RMSE matches `golden/rmse_small.txt`
   and `golden/rmse_default.txt` within 1e-9 relative tolerance. These
   goldens are self-generated from a known-good C run with `-t 1 --seed 42`;
   the patched Java reference jar cannot serve as a deterministic reference
   (see `reference-java/README.md`).

3. **Self-determinism** — repeated runs with `--seed 42 -t 1` produce
   byte-identical factor matrices.

4. **Sanity** — RMSE strictly decreases iter-over-iter; final RMSE in
   `[0.5, 2.0]`.

## Architecture

```
  DaCapo pre-sharded binary (.adj + .e4B zlib) files
               │
               ▼
         chi_binary_load     ← outside timed region (matches Java)
               │
               ▼
           Shard[]            ← split-array CSR: src[], dst[], weight[]
               │
               ▼
         engine_run           ← sliding-window, sub-interval batching,
           │                     async prefetch, chunked work-stealing
           ▼
         als_update           ← per-vertex Cholesky solve
           │                     (with per-update XtX + Xty malloc/free,
           ▼                      matching Java's BlockRealMatrix alloc shape)
      AlsCtx.factors
```

Modules:
- `chi_binary.{h,c}` — GraphChi-Java binary format reader (`.adj` + `.e4B` + `.intervalsjava`)
- `mm_loader.{h,c}` — Matrix Market parser (for the `fixtures/tiny.mm` test)
- `sharder.{h,c}` — in-memory two-pass sharder (used only for non-DaCapo `.mm` inputs)
- `shard.{h,c}` — Shard data structure (CSR + src-range query)
- `engine.{h,c}` — sliding-window engine with sub-interval batching + async prefetch
- `als.{h,c}` — ALS update kernel + Java-compatible factor init
- `cholesky.{h,c}` — vendored 20×20 Cholesky
- `thread_pool.{h,c}` — pthread pool with chunked work-stealing
- `rng.{h,c}` — bit-identical `java.util.Random` clone
- `alloc_track.{h,c}` — TRACKED_MALLOC / TRACKED_FREE macros with atomic counters

## Known divergences from Java

1. **Initial-factor seed.** C port uses `--seed 42` by default. Java DaCapo
   uses a wall-clock-seeded `new Random()`. The DaCapo stdout digest depends
   only on graph dimensions (printed via `println("Left N, Right M")` plus
   a few engine-lifecycle log lines), not on factor values, so this doesn't
   break the digest gate.

2. **Async prefetch.** The C port's prefetch thread hides container-construction
   latency only. Java's prefetch additionally hides disk I/O. For the in-memory
   case the allocation shape matches; wall-clock effect is smaller in C.

3. **`large` size deferred.** Phase 2. Current code path supports it if the
   pre-sharded files are present, but RMSE goldens are not committed.

4. **RMSE cannot be cross-validated against Java.** `setEnableDeterministicExecution(false)`
   means even with a fixed seed, Java's per-iter RMSE differs between runs.
   The C port is self-deterministic with `-t 1 --seed 42`, and its goldens
   serve as regression checks against our own port.
