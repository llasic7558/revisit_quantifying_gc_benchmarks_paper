## Allocation Pressure (vs Java DaCapo, default size)

Captured via JFR with `-XX:-UseTLAB` on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.
Raw data: `perf_harness/results_alloc_fidelity/luindex_default.jfr` (gitignored).

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocation count | 2.2M | 8.1M | 3.72× |
| Allocated bytes | 436.31 MB | 340.15 MB | 0.78× |
| Peak RSS / heap | 163.70 MB | 184.00 MB | 1.12× |

### Size distribution (% of total allocations)

| Bucket | C | Java |
|---|---:|---:|
| ≤ 16 B | 21.7% | 0.7% |
| 17–64 B | 50.5% | 79.6% |
| 65–256 B | 25.3% | 19.6% |
| 257–1024 B | 1.5% | 0.1% |
| > 1024 B | 1.0% | 0.0% |

### Top 5 Java allocation types (by bytes)

- `org.apache.lucene.codecs.lucene90.Lucene90PostingsFormat$IntBlockTermState` — 101.15 MB, 1.2M objects, 29.7% of total
- `byte[]` — 47.33 MB, 1.6M objects, 13.9% of total
- `org.apache.lucene.codecs.lucene90.Lucene90NormsProducer$3` — 36.05 MB, 1.2M objects, 10.6% of total
- `org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsWriter$PendingTerm` — 27.58 MB, 1.2M objects, 8.1% of total
- `int[]` — 26.58 MB, 188.9K objects, 7.8% of total

**Verdict: noted** (count note)
