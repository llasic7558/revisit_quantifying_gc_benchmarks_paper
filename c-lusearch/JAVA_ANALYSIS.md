# c-lusearch Java Workload Analysis

## Java Analysis

- DaCapo version: 23.11 MR2 Chopin.
- Java entry point: DaCapo `lusearch`, backed by Apache Lucene search over the lusearch query set.
- Upstream libraries: Lucene 9.7.0 jars bundled with the DaCapo Chopin distribution.
- Sources inspected: `LuceneSearcher.java`, c-luindex Lucene analyzer transliteration, DaCapo `dat/lusearch/queries`, and DaCapo `dat/luindex` linedoc inputs used to build the comparable C index.
- Small input: `dat/luindex/enwiki-anarchism-abydos.md` plus the first lusearch query files; the focused equivalence gate uses 10 query sets by default.
- Default input: the DaCapo lusearch query set over the default Lucene index shape; perf-harness execution continues to call `./lusearch -s default -t 1`.
- Java reference command: `python3 -m pytest c-lusearch/test_lusearch_equivalence.py --regenerate` compiles and runs `LuceneSearcher.java` against the same linedoc corpus and query directory used by the C validation index.
- Outputs: ordered TSV rows `(query_file, term, rank, doc_id, score)`, where rank `0` denotes no hits.
- Workload tested: load or build a Lucene-equivalent inverted index, lowercase single-term queries, perform BM25 scoring with Lucene defaults (`k1=1.2`, `b=0.75`), collect top-10 hits with Lucene tie-breaking, and write per-query ranked results.
- Threading: DaCapo can run with multiple search workers; the benchmark harness pins the comparison to one application thread via `-t 1`.
- Fidelity risks: output validity depends on comparing C and Java against the same index provenance. Validation now builds a fresh matching C index in a temporary directory and rejects missing or mismatched `index.meta.json` before comparing results. Allocation fidelity remains caveated because C does not reproduce Lucene's per-query codec/FST object churn.

In one paragraph: lusearch tests Lucene-style search throughput over a prebuilt text index: query parsing, term lookup, BM25 scoring over posting lists, top-N ranking, and per-query result materialization. For this C port, validity means the native search path produces the same ordered top-10 documents and six-decimal BM25 scores as the Java Lucene reference on the same corpus and query stream; it does not mean the C port has the same allocation profile as Java's Lucene codec internals.
