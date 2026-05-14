# Phase 9 BM25 Tolerance Calibration

Date: 2026-04-27

Measured per-pair divergence on the canonical DaCapo small corpus
(see `test_measure_tolerances` output captured at `/tmp/phase9_calibration.txt`).
Corpus: `dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md`
(single canonical file; matches the cpp-lusearch equivalence-harness convention).
Queries: `test_fixtures/queries_phase9.txt`. Reader/writer cells produced
2555 terms in common across every pair, 2455 (path, score) overlap pairs
per comparison.

## Observed deltas

| Pair                        | avg overlap | avg score err | max score err |
|-----------------------------|-------------|---------------|---------------|
| J/J vs J/cpp                | 1.0000      | 0.0000e+00    | 0.0000e+00    |
| J/J vs cpp/J                | 1.0000      | 0.0000e+00    | 0.0000e+00    |
| J/J vs cpp/cpp              | 1.0000      | 0.0000e+00    | 0.0000e+00    |
| J/cpp vs cpp/cpp            | 1.0000      | 0.0000e+00    | 0.0000e+00    |
| cpp/J vs cpp/cpp            | 1.0000      | 0.0000e+00    | 0.0000e+00    |

All five non-trivial pairs are bit-exact identical on the small corpus.
This validates the cumulative effect of the Phase 9 indexer fixes (Tasks
3 + 4) plus the cpp-lusearch interop fixes that landed in T8 (commits
28dad3a, 58ebb55, cd87a92, a0ea82c): writer-side and reader-side
divergence have both been driven to zero on this corpus.

## Chosen tolerances

| Constant                          | Value  | Rationale |
|-----------------------------------|--------|-----------|
| `SAME_PAIR_TOP_K_OVERLAP_MIN`     | 0.99   | observed 1.0; a single-doc reorder within Top-10 would flag immediately |
| `SAME_PAIR_SCORE_REL_ERROR_MAX`   | 1e-4   | observed 0.0; absorbs IEEE-754 rounding drift (~1 ULP at BM25 magnitudes), gates real noise |
| `CROSS_TOP_K_OVERLAP_MIN`         | 0.95   | observed 1.0; small extra headroom for cross-writer segment-ordering subtleties at default size |
| `CROSS_SCORE_REL_ERROR_MAX`       | 1e-3   | observed 0.0; one OOM looser than same-pair to absorb Java/cpp norm-encoding round-trips |
| `TIE_SCORE_EPSILON`               | 1e-6   | tie-break reorders permitted within this score delta (per design spec §7.3) |

Justification heuristic: each tolerance is set to "small but materially
nonzero" rather than the literal zero we measured, so that future
inadvertent FP-mode flips (e.g., `-ffast-math`, vector vs scalar BM25
reductions, Linux glibc vs macOS libm `log()` rounding) do not trip the
gate while still catching any real divergence well before it could
mask a regression.

## Comparison to c-luindex baseline (commit 89862ca)

| Constant                | c-luindex baseline | Phase 9 (here) | Tightening |
|-------------------------|--------------------|----------------|------------|
| top-K overlap (same)    | 0.40 (HIT_MISS)    | 0.99           | ~2.5x |
| top-K overlap (cross)   | 0.08 (TOP10)       | 0.95           | ~12x |
| score rel error         | 1.50               | 1e-4 / 1e-3    | 4-5 OOM |

The c-luindex baseline was calibrated to absorb writer-side divergence
(c-luindex emits an index that disagrees structurally with Lucene's,
producing per-query Top-10s that overlap by single digits). Phase 9
operates with Tasks 3 + 4 fixed, so the residual gulf is reader/
floating-point only, and on the small corpus it is in fact zero. The
new tolerances reflect that floor.

## Open follow-ups

- Re-measure on `default`-size corpus (multi-file, multi-segment) before
  T10 closes; if cross-writer pairs degrade above 1e-3 score error or
  below 0.95 overlap there, file as Phase 9 EXIT debt rather than
  silently relaxing the bound.
- Linux measurement hosts (a1.metal, c6g.metal) may exhibit subtle FP
  differences from the macOS dev box used for this calibration. If the
  gate flakes on Linux at the 1e-4 / 1e-3 envelope, the diagnostic
  `test_measure_tolerances` should be re-run there first to determine
  whether the drift is real (regression) or platform noise (relax).
