# c-sunflow Fidelity Assessment

## Status: INCLUDED in study (with allocation-pressure caveat)

100% pixel-equivalent rendering against the Java DaCapo sunflow benchmark.
See `../C_BENCHMARKS.md` for output and algorithm details.

## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, OpenJDK 21.0.10.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 3.54 MB | 17.72 GB | 5,131.13× |
| Peak RSS / heap | 5.03 MB | 146.00 MB | 29.04× |

**Verdict: flagged** (bytes flag, RSS flag) — see
`../docs/allocation-fidelity.md` for methodology.

The C port has Vec3, Ray, and HitRecord values living on the stack of every
ray-trace call; Java allocates them per-call on the heap. The earlier
"heap-alloc mode" fix (`SUNFLOW_HEAP_ALLOC` macro) that brought the C
allocation count up to ~118K is not in the binary that produced these
numbers — the host build was the default stack-allocated variant. Until that
mode is enabled in the measured binary, the sunflow comparison measures
ray-tracing math, not memory management.
