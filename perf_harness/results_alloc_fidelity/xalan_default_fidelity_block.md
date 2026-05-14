## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 2.03 GB | 4.48 GB | 2.21× |
| Peak RSS / heap | 2.50 MB | 138.00 MB | 55.20× |

**Verdict: flagged** (RSS flag)
