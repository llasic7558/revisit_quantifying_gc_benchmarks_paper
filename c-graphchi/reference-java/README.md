# c-graphchi reference Java jar

`PatchedALS.java` wraps GraphChi-Java's unmodified `ALSMatrixFactorization`
engine with:

1. **Fixed-seed factor initialization.** Reflects into `HugeDoubleMatrix.data`
   after the first `engine.run()` allocation and overwrites the values with
   `new Random(seed).nextDouble()` output.
2. **Per-iteration RMSE dump.** Calls `engine.run(w, 1)` five times instead of
   `engine.run(w, 5)`, so `ctx.isLastIteration()` is true on every invocation.
   After each run, the `rmse` field (squared-error sum) is read via reflection
   and converted to RMSE.

## Build

```bash
./build.sh
```

Requires JDK 11+ on `$PATH`. Reads the DaCapo-bundled
`dacapo-23.11-MR2-chopin/jar/graphchi/graphchi-0.2.2.jar`, writes
`PatchedALS.jar`.

## Use as a reference? — no, it cannot be a deterministic reference.

GraphChi-Java calls `engine.setEnableDeterministicExecution(false)`. Parallel
vertex updates within an iteration run in non-deterministic order, so even with
a fixed RNG seed, the per-iter RMSE values *differ across runs of the same
jar*. Two invocations of `PatchedALS` on the same input with the same seed
produce different `iter=N rmse=<v>` lines.

This is not a bug in PatchedALS — it's a property of GraphChi-Java's engine
for this benchmark. As a consequence, the C port's RMSE validation gate
(`make test-validation` → `check_rmse.py`) uses a **self-generated** golden
file (`golden/rmse_small.txt`, `golden/rmse_default.txt`) from a known-good
C run with `-t 1 --seed 42`, not a Java reference.

## What PatchedALS is still useful for

- Sanity-checking that Java and C produce RMSE values in the same range (both
  should land around 0.7–1.0 for Netflix-on-D=20).
- Verifying the seed-injection path works (running `PatchedALS` twice gives
  different RMSEs, confirming non-determinism is the cause).
- Producing reference factor matrices *after a given run*, which can be
  compared element-wise to a C run with `--seed 42 -t 1 --write-factors`.
  (Differences beyond ~1e-2 indicate algorithmic divergence; closer than that
  is noise from update ordering.)

## Run

```bash
java -cp PatchedALS.jar edu.cmu.graphchi.apps.PatchedALS \
    ../../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K 2 42
```
