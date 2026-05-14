# cpp-lusearch — Faithful Port of Lucene's Search Path as Used by DaCapo

**Date:** 2026-04-23
**Status:** Design approved, pending phased implementation plans
**Scope:** Per-benchmark design brief for cpp-lusearch, chosen as the next extension beyond cpp-biojava to test whether the pilot's Outcome-Y signal generalizes to a heavy-churn workload. Amends the umbrella `2026-04-22-cpp-faithful-ports-design.md` §14 sequencing.

## 1. Why cpp-lusearch, and why now

The cpp-biojava pilot confirmed **Outcome Y** on Linux (A1 ≈ C, A3 ≈ 1.45× C) for a streaming, refcount-1-dominant workload. The pilot spec §9 explicitly said: *"test one more heavy-churn benchmark before extending further."* That hasn't been done yet.

**lusearch is the right heavy-churn test:**
- 2.2M allocations at default size (vs biojava's 7,690 at small)
- Diverse object lifetimes (short-lived per-query state + long-lived index structures)
- Multi-threaded query partitioning in the Java original
- Real Lucene idioms (AttributeSource-style shared mutation, `HitQueue` priority queue, BM25 scoring pipeline)

If A3 still shows a meaningful delta on lusearch, the paper's generality claim is anchored on two benchmarks with very different allocation profiles — biojava (streaming, refcount-1) and lusearch (heavy churn, diverse lifetimes). If the delta shrinks or inverts, that is itself a publishable finding and the study methodology shifts.

**sunflow, graphchi, xalan, h2 are deferred** behind this decision gate. The cpp-sunflow design doc (`2026-04-23-cpp-sunflow-design.md`) stays on disk for future reference but is not the next plan.

## 2. Goal

Add a third row — C++ + `shared_ptr` faithful Lucene search-path port — to the DaCapo lusearch comparison table.

| Row | Representation |
|---|---|
| Java + stock GC | `dacapo-23.11-MR2-chopin.jar` lusearch |
| C + malloc/free | existing `c-lusearch/` (simplified BM25 searcher) |
| **C++ + shared_ptr, Java-shaped** | **new `cpp-lusearch/` — this design** |

## 3. Key scope decisions

### 3.1 Skip cpp-luindex entirely

The existing `c-luindex` already produces a simplified inverted-index binary format that `c-lusearch` reads via `index_load()`. **cpp-lusearch reads the same format.** We do not need to port luindex to measure the search path.

This skips ~4–5 sessions from the umbrella spec's §14 Lucene-tier estimate. If the paper later needs three-row coverage of the indexing path too, cpp-luindex becomes a separate follow-up.

### 3.2 Skip the analyzer layer

DaCapo lusearch provides **already-tokenized** query files (`query0000.txt` etc.) in `dacapo-23.11-MR2-chopin/dat/lusearch/`. The Java benchmark's query pipeline is:

```
query0000.txt → StandardAnalyzer → TokenStream → String terms → TermQuery[] → BooleanQuery
```

But the C port (and Java DaCapo lusearch itself) reads pre-tokenized terms — the StandardAnalyzer / TokenStream / AttributeSource layer doesn't run at search time. That whole subsystem is out of scope for cpp-lusearch.

This is a major simplification from umbrella spec §8.2 which listed the full Analyzer/TokenStream layer under `cpp-common/lucene/`. For cpp-lusearch specifically, we **don't need it.** When/if cpp-luindex follows, it will need the analyzer — at that point `cpp-common/lucene/` grows to include TokenStream + AttributeSource. Not now.

### 3.3 Below-codec boundary (L3 from umbrella spec §8)

`cpp-lusearch/IndexReader` implementations read the **c-luindex simplified binary format**, not Lucene's BlockTree codec. Matches what `c-lusearch` already does. The L3 methods-section disclosure from umbrella spec §8.1 still applies:

> *"Lucene's codec layer uses hand-tuned primitive arrays to avoid allocation. We preserve the Java class graph above the codec (IndexReader, IndexSearcher, Query, Similarity) and use c-luindex's simplified in-memory inverted index below. This isolates the study's measurement from Lucene-specific allocation avoidance."*

## 4. Reachable class graph

Scoped to what Java DaCapo lusearch actually instantiates during a `-s small` run. Expected ~20–30 classes:

**IndexReader hierarchy** (~6 classes):
`IndexReader` (abstract) → `DirectoryReader` → `StandardDirectoryReader`; `LeafReader` (abstract) → `SegmentReader`; `Terms` (abstract) → concrete; `PostingsEnum` (abstract) → concrete.

**Search** (~8 classes):
`IndexSearcher`, `Query` (abstract) → `TermQuery`, `BooleanQuery`, `BooleanClause`; `Weight` (abstract) → `TermQuery.TermWeight`, `BooleanWeight`; `Scorer` (abstract) → `TermScorer`, `BooleanScorer`.

**Similarity + scoring** (~4 classes):
`Similarity` (abstract) → `BM25Similarity`; `SimScorer` (abstract) → `BM25Scorer`; `CollectionStatistics`, `TermStatistics`.

**Top-N collection** (~4 classes):
`Collector` (abstract) → `TopScoreDocCollector`; `TopDocs`, `ScoreDoc`, `HitQueue` (which is a `PriorityQueue` subclass in Lucene).

**Support** (~4 classes):
`BytesRef`, `IntsRef`, `Term`, `Document` (minimal — only for TopDocs display).

**Total estimate: 25–30 classes.** Much smaller than the sunflow estimate (80–120). Confirmed in Phase 0 via JFR on a real DaCapo lusearch run.

## 5. Correctness gate

Validate cpp-lusearch output against the Java DaCapo lusearch reference — the same gate `c-lusearch` already uses.

DaCapo lusearch writes per-query result files containing `(doc_id, score, doc_text)` triples in rank order. `c-lusearch/test_lusearch_equivalence.py` compares C output against Java output for:
- **Exact rank match** across all queries
- **BM25 score byte-identical** (same Lucene SmallFloat encoding for norms, same IDF/TF formulas)
- **Top-N doc_id agreement** at all positions

cpp-lusearch reuses the same `test_lusearch_equivalence.py`, pointed at the cpp binary. Byte-identical output at small/default/large is the hard gate.

## 6. Algorithm source

**Reuse from c-lusearch.** The C port's BM25 math, SmallFloat norm encoding, top-N min-heap, and simplified index-reader are already byte-identical vs Java. cpp-lusearch's virtual method bodies transliterate that C code, wrapped in Java-shaped classes.

The "Java shape" comes from upstream Lucene 9.x — method signatures, class hierarchies, AttributeSource-style patterns where relevant to the search path (which, post-§3.2, means none).

## 7. Fidelity rules (inherited)

Same as umbrella spec §6 and cpp-biojava/a3. Briefly:

1. Every heap-allocated Java object → `std::shared_ptr<T>`. Includes `ScoreDoc`, `BytesRef`, `Term` — all the "value-like" classes that Lucene actually heap-allocates.
2. No `final`, no devirtualization. `Query::createWeight`, `Scorer::iterator`, `Similarity::scorer` all stay virtual.
3. Algorithm bodies from c-lusearch. Structure from Lucene.
4. Byte-identical output gate blocks all measurement.
5. Singletons via Meyer's statics where Java uses one.

## 8. Repository layout

```
benchmarks/
├── c-lusearch/                # existing — untouched
├── cpp-common/                # existing
│   └── lucene/                # created here, for lusearch only (subset of umbrella §8.2)
│       ├── BytesRef.{hpp,cpp}
│       ├── IntsRef.{hpp,cpp}
│       ├── Term.{hpp,cpp}
│       ├── Document.{hpp,cpp}
│       └── PriorityQueue.{hpp,cpp}   # templated base for HitQueue
├── cpp-lusearch/              # NEW
│   ├── CMakeLists.txt
│   ├── IndexReader.{hpp,cpp}
│   ├── DirectoryReader.{hpp,cpp}
│   ├── SegmentReader.{hpp,cpp}
│   ├── Terms.{hpp,cpp}
│   ├── PostingsEnum.{hpp,cpp}
│   ├── SimplifiedInvIndex.{hpp,cpp}  # reader for c-luindex's output format
│   ├── IndexSearcher.{hpp,cpp}
│   ├── Query.{hpp,cpp}
│   ├── TermQuery.{hpp,cpp}
│   ├── BooleanQuery.{hpp,cpp}
│   ├── Weight.{hpp,cpp}
│   ├── Scorer.{hpp,cpp}
│   ├── Similarity.{hpp,cpp}
│   ├── BM25Similarity.{hpp,cpp}
│   ├── Collector.{hpp,cpp}
│   ├── TopScoreDocCollector.{hpp,cpp}
│   ├── TopDocs.{hpp,cpp}
│   ├── ScoreDoc.{hpp,cpp}
│   ├── HitQueue.{hpp,cpp}
│   ├── norms.{hpp,cpp}              # SmallFloat encoding, from c-lusearch
│   ├── main.cpp                     # bench::parse_args entry
│   ├── test_*_main.cpp              # unit tests
│   ├── test_lusearch_equivalence.py # reused from c-lusearch
│   └── scratch/
```

`cpp-common/lucene/` is created for cpp-lusearch's shared needs only. When/if cpp-luindex follows, it will expand with TokenStream + Analyzer + AttributeSource.

## 9. Phased decomposition

~6–8 sessions total. Each phase its own `writing-plans` invocation.

| Phase | Work | Est. sessions |
|---:|---|---:|
| **0** | Research & scaffold: JFR class-load + method-sampling profile on Java DaCapo lusearch **at default size** to enumerate reachable classes + hot methods. Set up `cpp-lusearch/` skeleton, CMake, `benchmarks.yaml` entry. Extract c-lusearch's `index_reader.c` binary format spec. Stub `test_lusearch_equivalence.py` (default-primary, small-sanity) using the c-lusearch version. Produce `REACHABLE_SET.md` + `PORT_POLICY.md` (hot-path-full / cold-path-stub ≥ 10 JFR samples threshold). Default size is the primary correctness target per user direction 2026-04-23. | 2 |
| **1** | Shared primitives in `cpp-common/lucene/`: `BytesRef`, `IntsRef`, `Term`, `Document`, templated `PriorityQueue`. Unit tests per class. | 1 |
| **2** | Simplified inverted-index reader: `SimplifiedInvIndex` class reading c-luindex's format, plus the `Terms` / `PostingsEnum` abstract+concrete pair that `IndexReader` exposes. Port body from `c-lusearch/index_reader.c`. | 1 |
| **3** | IndexReader hierarchy: `IndexReader` / `DirectoryReader` / `StandardDirectoryReader` / `LeafReader` / `SegmentReader`. Virtuals preserved; no `final`. | 1 |
| **4** | Similarity + scoring: `Similarity` abstract, `BM25Similarity`, `SimScorer`, `BM25Scorer`, norms (SmallFloat encoding from `c-lusearch/norms.c`). | 1 |
| **5** | Query + search: `Query` abstract + `TermQuery`, `BooleanQuery`, `BooleanClause`; `Weight` abstract + concretions; `Scorer` abstract + `TermScorer`, `BooleanScorer`; `IndexSearcher`. | 1–2 |
| **6** | Top-N collection + integration: `Collector` / `TopScoreDocCollector` / `HitQueue` / `TopDocs` / `ScoreDoc`. Port `main.cpp` equivalent of `c-lusearch/lusearch.c`. Full end-to-end run. | 1 |
| **7** | Validation: byte-identical vs Java DaCapo at small/default/large. Alloc-count sanity check. | 0.5 |
| | **Total** | **~7–9 sessions** |

If Phase 0 reveals the reachable set is larger than expected, phases split further. If smaller, phases merge.

## 10. Decision gate after cpp-lusearch lands

Applying the pilot's §9 decision rule to a 2-benchmark dataset (biojava + lusearch):

| Outcome | Lusearch A3 vs C at default | Interpretation | Next step |
|---|---|---|---|
| **Y confirmed** | A3 ≥ 1.3× C, statistically significant | Signal generalizes beyond biojava. Third row is real. | Paper uses biojava + lusearch. Optionally add cpp-xalan for a third data point if reviewers want it. cpp-sunflow / cpp-graphchi / cpp-h2 remain deferred. |
| **Y weakens** | A3 = 1.05–1.3× C | Signal attenuates with heavier churn. Still publishable but weaker claim. | Add one more benchmark (xalan, the highest-volume one) to anchor. |
| **Y inverts** | A3 ≈ C on lusearch | Biojava's A3 delta may have been workload-specific. | Revisit methodology. Possibly the A1-only extension is the actual finding. |

This decision gate is explicit so the E1 path either terminates with 2–3 benchmarks or expands with justification, not by default.

## 11. Build + harness integration

Same pattern as cpp-biojava:

```yaml
- name: lusearch-cpp
  tags: [core, cpp-port]
  description: "Lucene search — C++ shared_ptr port of Lucene 9.x search path (below-codec simplified)"
  c:
    cwd: cpp-lusearch
    binary: ./lusearch
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds: {small: 2, default: 30, large: 300}
  java:
    dacapo_name: lusearch
    cache_warmup:
      - "dacapo-23.11-MR2-chopin.jar"
      - "dacapo-23.11-MR2-chopin/dat/lusearch/*"
    warmup_iterations: {small: 1, default: 3, large: 2}
    oracle_csv: "../oracles/lusearch_{size}_liveness.csv"
    heap_sweep: ["64m", "128m", "256m", "512m", "1g"]
    heap_sweep_multipliers: [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    expected_seconds: {small: 5, default: 60, large: 600}
```

cpp-lusearch reuses the index that `c-luindex` produces (or that `c-luindex`'s Linux build produces on the measurement host). No cpp-luindex dependency.

## 12. Out of scope

- **cpp-luindex** — deferred. The measurement is of the search path; index building is not measured.
- **Full Lucene analyzer / TokenStream / AttributeSource layer** — not reached by the search path in DaCapo lusearch.
- **Lucene codec layer** — L3 boundary, replaced by `SimplifiedInvIndex` reading c-luindex's binary format.
- **Multi-threaded query partitioning** — the Java benchmark uses thread pools. cpp-lusearch can match this (std::thread) if Phase 0 shows it materially affects allocation measurement; otherwise single-threaded. Decided in Phase 5 or 6.
- **Other cpp-* benchmarks (sunflow, graphchi, xalan, h2)** — gated on the §10 decision after cpp-lusearch measures.

## 13. Open questions for Phase 0

1. What's the exact reachable Lucene class set under `-s small`? (Empirical answer via JFR class-load profiling.)
2. Does DaCapo lusearch use `TermQuery`-only queries or does it build `BooleanQuery` composites?
3. Are there any `DocValues` or `Sort` classes in the reachable set that I haven't enumerated?
4. Does Java DaCapo lusearch run multi-threaded at `-s small`? How is allocation distributed across threads?
5. Is the "doc_text" in the result file stored as a Lucene `StoredField`, or is it read from a separate `.txt` file? (Affects `Document` class scope.)
6. Does the Java run exercise query scoring only, or also highlighting / field extraction?
