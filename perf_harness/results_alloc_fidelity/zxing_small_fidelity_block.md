## Allocation Pressure (vs Java DaCapo, small size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 4.63 MB | 99.00 MB | 21.38× |
| Peak RSS / heap | 2.59 MB | 99.00 MB | 38.17× |

**Verdict: flagged** (bytes flag, RSS flag)
