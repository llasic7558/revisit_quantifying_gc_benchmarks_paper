# c-zxing Fidelity Assessment

## Status: INCLUDED at small size only (with allocation-pressure caveat)

100% decode match against ZXing Java on the 22 android images at small size.
At default size the C port hits a 44% vs 76% decode gap (missing Aztec /
MaxiCode formats) — see `../C_BENCHMARKS.md`.

## Allocation Pressure (vs Java DaCapo, small size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, OpenJDK 21.0.10.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 4.63 MB | 99.00 MB | 21.38× |
| Peak RSS / heap | 2.59 MB | 99.00 MB | 38.17× |

**Verdict: flagged** (bytes flag, RSS flag) — see
`../docs/allocation-fidelity.md` for methodology.

The C port reuses `BitMatrix` and image-buffer allocations across the 22
images; Java's ZXing pipeline instantiates per-image. Output decodes are
identical; allocator workloads are not.
