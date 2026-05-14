## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 453.46 MB | 1.53 GB | 3.46× |
| Peak RSS / heap | 43.49 MB | 159.00 MB | 3.66× |

**Verdict: noted** (bytes note, RSS note)
