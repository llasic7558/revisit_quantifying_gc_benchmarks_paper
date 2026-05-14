## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 3.36 GB | 10.52 GB | 3.13× |
| Peak RSS / heap | 98.21 MB | 479.00 MB | 4.88× |

**Verdict: noted** (bytes note, RSS note)
