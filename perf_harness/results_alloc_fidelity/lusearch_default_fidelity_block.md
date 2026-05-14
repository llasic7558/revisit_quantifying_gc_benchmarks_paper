## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 121.05 MB | 22.40 GB | 189.46× |
| Peak RSS / heap | 96.74 MB | 144.00 MB | 1.49× |

**Verdict: flagged** (bytes flag)
