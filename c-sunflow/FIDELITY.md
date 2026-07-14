# c-sunflow Fidelity Assessment

## Status: INCLUDED in study at small/default (reduced-kernel scope)

The C port is valid as a reduced ray-tracing kernel at `small` and `default`.
It preserves the rendered image and ray-tracing work counters, but it does not
preserve Java's heap-allocation shape for hot-path math objects.

## Output and workload validation

Validation command:

```bash
cd benchmarks
python3 -m pytest c-sunflow/test_sunflow_equivalence.py -v
SUNFLOW_SIZE=default python3 -m pytest c-sunflow/test_sunflow_equivalence.py -v
```

Default-size gate (`1024x1024`) now uses the committed Java golden
`golden/render_default_1024x1024.ppm`.

| Metric | C default | Java golden | Result |
|---|---:|---:|---|
| Resolution | 1024x1024 | 1024x1024 | exact |
| Pixel agreement | 100.0% | reference | pass |
| PSNR | 100.80 dB | reference | pass |
| Non-black pixels | 95.8% | reference | pass |
| Color clusters | 27 | reference | pass |
| Pixels shaded | 1,048,576 | 1,048,576 | exact |
| Rays cast | 5,116,140 | 5,116,140 | exact |
| Ray-triangle tests | 188,881,948 | 188,881,948 | exact |
| Ray-sphere tests | 19,188,580 | 19,188,580 | exact |
| BVH nodes traversed | 531,415,668 | 531,415,668 | exact |

The C default render is deterministic across repeated `-t 1` runs and between
`-t 1` and `-t 4`. The C stdout checksum for the default PPM is `b3adb0e4`;
the Java golden checksum is `94a38493`. The checksum difference is expected
because a small number of byte-level floating-point differences remain, while
the pixel-agreement and PSNR gates pass with wide margin.

## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, OpenJDK 21.0.10.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 3.54 MB | 17.72 GB | 5,131.13× |
| Peak RSS / heap | 5.03 MB | 146.00 MB | 29.04× |

**Verdict: flagged** (bytes flag, RSS flag) — see
`../docs/allocation-fidelity.md` for methodology.

The C default run allocates 26 objects / 3.54 MB in the measured binary, while
the Java reference wrapper's instrumented object model records 988,538,740
allocations / 28.22 GB for the same render counters. The C port has `Vec3`,
`Ray`, and `HitRecord` values living on the stack of every ray-trace call;
Java allocates them per call on the heap. Until a measured heap-alloc mode is
added, the sunflow comparison measures ray-tracing math and output validity,
not Java-like memory-management pressure.
