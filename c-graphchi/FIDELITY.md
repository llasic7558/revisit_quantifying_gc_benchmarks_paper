# c-graphchi Fidelity Assessment

## Status: INCLUDED in study

DaCapo digest match for `small` (`6a08dea2…`) and `default` (`126f6aea…`).
See `../C_BENCHMARKS.md` for the ALS algorithm and shard-format details.

## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, OpenJDK 21.0.10.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 3.36 GB | 10.52 GB | 3.13× |
| Peak RSS / heap | 98.21 MB | 479.00 MB | 4.88× |

**Verdict: noted** (bytes note, RSS note) — see
`../docs/allocation-fidelity.md` for methodology.

This is the strongest aggregate-mode result: both sides allocate in the
multi-GB range for the 1M-rating workload, with Java doing ~3× more bytes
(plausibly object headers + GraphChi engine objects) and ~5× higher peak
heap. Same regime, no order-of-magnitude gap. C and Java are doing genuinely
comparable allocator work for the per-vertex Cholesky solve plus
sliding-window edge-data load.
