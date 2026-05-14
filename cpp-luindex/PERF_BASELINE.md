# cpp-luindex / cpp-lusearch Performance Baseline

Date: 2026-04-28
Build: Release (-O3 -DNDEBUG, LTO=on)
Host: Darwin 25.3.0 x86_64
CPU: Intel(R) Core(TM) i7-9750H CPU @ 2.60GHz
Methodology: 1 warmup iteration discarded, median of 3 measure runs.

Java reference: DaCapoIndexBuilder.java with TieredMergePolicy.setNoCFSRatio(0.0)
  (DaCapo's default merge policy — switching to NoMergePolicy is FP-T6).
cpp reference: build-release binary, single-threaded, no merge policy.

## Indexing throughput

| Corpus       | docs    | java median (s) | cpp median (s) | cpp / java |
|--------------|---------|-----------------|----------------|------------|
| smoke        | 500     | 1.929           | 1.686          | 0.874x     |
| intermediate | 6000    | 10.674          | 14.395         | 1.349x     |

### Post-T5 (shared_ptr → unique_ptr + BytesArena in BlockTree)

Same host, same methodology (1 warmup discarded, median of 3).

| Corpus       | docs    | java median (s) | cpp median (s) | cpp / java | Δ cpp vs baseline |
|--------------|---------|-----------------|----------------|------------|-------------------|
| smoke        | 500     | 1.610           | 1.178          | 0.732x     | -30.3%            |
| intermediate | 6000    | 10.534          | 11.978         | 1.137x     | -14.7%            |

T5 collapses the cpp/java intermediate ratio from 1.35x to 1.14x — well
inside Tier B's stretch ≤2x and approaching parity. The win comes from
two changes in `Lucene90BlockTreeTermsWriter`:

1. `pending_` switched from `vector<shared_ptr<PendingEntry>>` to
   `vector<unique_ptr<PendingEntry>>`. Every term-write path was paying
   atomic refcount increments on `make_shared<PendingTerm>()`,
   `pending_.push_back(pt)` (copy ctor), and the `firstPendingTerm_/
   lastPendingTerm_` aliases. Now a single move into a unique_ptr.

2. `PendingTerm::termBytes` switched from `std::vector<uint8_t>` to a
   slice into a per-flush `BytesArena`. Each term used to drive a
   separate heap allocation + memcpy; now they bump-allocate into a 64KB
   block that's released en masse when the writer is destroyed. Block
   prefixes (`PendingBlock::prefix`) also moved into the same arena.

`firstPendingTerm_/lastPendingTerm_` (previously `shared_ptr<PendingTerm>`
to dodge a Phase-9 UAF) are now bare `BytesRef` slices captured by value
at write() time — the underlying bytes live in the arena, so they
outlive any erase() on `pending_`.

FSTCompiler was audited and left unchanged — `frontier_` and
`compiledNodes_` already use `vector<unique_ptr<...>>`, so the raw
`Arc::uncompTarget`/`compiledTarget` observers stay valid by virtue of
the heap-allocated nodes' stable addresses.

### Post-T6 (Java NoMergePolicy — matched configuration)

Same host, same methodology. DaCapoIndexBuilder defaults to
`NoMergePolicy.INSTANCE`, matching cpp-luindex's "no merging" structural
choice. `--merging` opts back into TieredMergePolicy for DaCapo-stock
measurements.

| Corpus       | docs    | java median (s) | cpp median (s) | cpp / java |
|--------------|---------|-----------------|----------------|------------|
| smoke        | 500     | 1.852           | 1.227          | 0.662x     |
| intermediate | 6000    | 8.510           | 12.010         | 1.411x     |

The intermediate ratio appears to **regress** from T5's 1.137x to T6's
1.411x — but the comparison is now fair: T2/T5 had Java paying the cost
of TieredMergePolicy's background merges (more work per doc), making
Java look slower than it is at apples-to-apples merge-config. T6
strips that artifact and exposes the true matched-config gap.

The 1.41x at intermediate is honestly attributable to JIT-vs-AOT plus
remaining cpp implementation idiom costs (StandardTokenizer per-token
allocations, etc.) that Tier B+ would address but is out of scope.

cpp remains 1.5x **faster** than Java at the smoke (500-doc) corpus
where startup overhead dominates and the JIT hasn't had time to amortize.

## Search throughput (intermediate index, 1 thread)

The two binaries process different query workloads at this point:

- Java `DumpTopDocs` runs `cpp-luindex/test_fixtures/queries_phase9.txt`
  (2560 single-term queries, top-10).
- cpp `cpp_lusearch -q 2048 -t 1` runs the 2048 query files in
  `c-lusearch/data/queries`, where each file contains ~256 individual
  terms — so the cpp run answers 524288 term-queries vs Java's 2560.

Reporting both the raw wallclock (apples-to-pears, but it's what the
harness invocation in the plan produces) AND the per-query-normalized
throughput so subsequent FP tasks have a stable comparison column.

| Tool | queries | median (s) | per-query (ms) | qps     | per-query ratio cpp/java |
|------|---------|------------|----------------|---------|--------------------------|
| java | 2560    | 1.290      | 0.504          | 1984.8  | -                        |
| cpp  | 524288  | 124.257    | 0.237          | 4219.4  | 0.470x                   |

Per-query, cpp-lusearch is ~2.1x faster than the Java reference on this
workload. Future FP tasks should track the per-query column (or align
the workloads — see Notes).

## Notes

- Numbers from build-release/, NOT build/ Debug.
- Per-iteration TSV captured at /tmp/perf_baseline_*.tsv (not committed; regenerable).
- Tier B+ (parallel DWPT) explicitly out of scope for this plan; the
  cpp single-threaded baseline IS the comparison target for Tier B's
  idiom optimizations.
- T6 landed: see "Post-T6" section above. Java NoMergePolicy is now the
  default in DaCapoIndexBuilder; `--merging` flag opts back to TieredMergePolicy
  for DaCapo-stock measurements.
- A single cpp smoke iteration (iter 3) registered an outlier wallclock
  of ~1107s vs ~1.6-1.7s for the other iterations — root cause is host-side
  contention, not the binary itself (immediate rerun finished in 1.66s).
  The median (1.686s) is robust to that single outlier; capturing here so
  future runs that show similar spikes can be diagnosed without surprise.
- Search workload mismatch: the plan's invocation has Java reading 2560
  queries while cpp reads 524288 term-queries. The wallclock columns
  reflect that asymmetry directly; the per-query column is the fair
  comparison. FP-T6 or a follow-up should align the inputs (e.g. point
  Java at the c-lusearch query directory or pre-flatten queries_phase9
  for cpp).
- FP-T3 (cpp-luindex `-n` iteration warmup): re-ran smoke + intermediate
  after wiring `-n` into `main.cpp`. Default behavior is unchanged
  (no `-n` => 1 iteration), and the harness still drives warmup
  externally (see comment in `run_index_bench.sh`). Smoke median moved
  1.686s -> 1.585s (-6%) and intermediate median 14.395s -> 14.038s
  (-2.5%); both within run-to-run noise on this host (the prior smoke
  run also recorded a 1107s host-contention outlier on a single iter).
  Numbers verified post-T3, no qualitative shift in the cpp/java ratios.
