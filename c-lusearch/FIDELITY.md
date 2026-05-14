# c-lusearch Fidelity Assessment

## Status: INCLUDED in study (with allocation-pressure caveat)

Output equivalence, algorithm equivalence, and inclusion details are tracked
in `../C_BENCHMARKS.md`. The C port byte-matches Lucene's BM25 scoring on the
DaCapo query set, with the per-thread top-N ranked output checked against the
Java reference.

## Allocation Pressure (vs Java DaCapo, default size)

Captured via JFR with `-XX:-UseTLAB` on ip-172-31-24-155, OpenJDK 21.0.10.
Raw data: `perf_harness/results_alloc_fidelity/lusearch_default.jfr` (gitignored).

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocation count | 3.0M | 271.7M | 89.66× |
| Allocated bytes | 121.05 MB | 11.99 GB | 101.41× |
| Peak RSS / heap | 96.73 MB | 146.00 MB | 1.51× |

### Size distribution (% of total allocations)

| Bucket | C | Java |
|---|---:|---:|
| ≤ 16 B | 71.3% | 5.6% |
| 17–64 B | 6.9% | 78.0% |
| 65–256 B | 21.2% | 15.6% |
| 257–1024 B | 0.3% | 0.7% |
| > 1024 B | 0.3% | 0.0% |

### Top 5 Java allocation types (by bytes)

- `byte[]` — 4.11 GB, 63.0M objects, 34.3% of total
- `org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame` — 1.12 GB, 7.2M objects, 9.4% of total
- `org.apache.lucene.store.ByteArrayDataInput` — 911.06 MB, 39.8M objects, 7.4% of total
- `org.apache.lucene.codecs.lucene90.Lucene90PostingsFormat$IntBlockTermState` — 669.76 MB, 8.0M objects, 5.5% of total
- `org.apache.lucene.util.fst.FST$Arc` — 545.15 MB, 7.1M objects, 4.4% of total

**Verdict: flagged** (count flag, bytes flag) — see
`../docs/allocation-fidelity.md` for the methodology and headline finding.

The C port reuses scoring buffers across the 524K-query workload; Java's
inverted-index decode allocates short-lived `byte[]` views and FST arcs per
query. Output is BM25-equivalent; allocator workload is not.

Caveat: JFR captured ~53% of the bytes that `-Xlog:gc` reported allocated
(4 GB JFR cap on a 12 GB allocation flow). True byte ratio is closer to ~200×.
