## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 3.54 MB | 17.72 GB | 5131.13× |
| Peak RSS / heap | 5.02 MB | 146.00 MB | 29.06× |

**Verdict: flagged** (bytes flag, RSS flag)
