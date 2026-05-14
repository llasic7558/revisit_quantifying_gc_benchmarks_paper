## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 8.41 KB | 9.05 GB | 1128364.25× |
| Peak RSS / heap | 1.62 MB | 224.00 MB | 138.51× |

**Verdict: flagged** (bytes flag, RSS flag)
