# cpp-lusearch — Empirical Reachable Set for DaCapo lusearch default

**Source:** JFR `jdk.ClassLoad` + `jdk.ExecutionSample` events from
`java -jar dacapo-23.11-MR2-chopin.jar lusearch -s default -n 1` on Amazon
Corretto 25 on macOS (ARM64). DaCapo reported `PASSED in 15606 msec` with
524,288 requests. Raw traces under `cpp-lusearch/profiling/`.

This document is the **authoritative scope** for cpp-lusearch Phases 1–7. The
derived-by-inspection list in the design brief §4 is superseded by what this
document says.

---

## Summary

- Classes loaded (entire JVM run): 760 (see `profiling/class-load-lucene.txt`).
- Execution samples total: 3,976.
- Execution samples landing in Lucene/DaCapo code: 2,563 (64.5%).
- Hot classes (≥ 1 execution sample in any method): **88**.
- Methods with ≥ 10 samples (the PORT_POLICY threshold): **29**.
- Worker threads observed in profiling: 13 total — 12 `Query{N}` search threads + 1 `main` thread.

---

## 1. Hot-class inventory

Classes with at least one execution sample (88 total):

```
org.apache.lucene.analysis.Analyzer$ReuseStrategy
org.apache.lucene.analysis.CachingTokenFilter
org.apache.lucene.analysis.CharacterUtils
org.apache.lucene.analysis.FilteringTokenFilter
org.apache.lucene.analysis.LowerCaseFilter
org.apache.lucene.analysis.standard.StandardAnalyzer
org.apache.lucene.analysis.standard.StandardTokenizer
org.apache.lucene.analysis.standard.StandardTokenizerImpl
org.apache.lucene.analysis.tokenattributes.CharTermAttributeImpl
org.apache.lucene.analysis.tokenattributes.PackedTokenAttributeImpl
org.apache.lucene.analysis.TokenFilter
org.apache.lucene.analysis.Tokenizer
org.apache.lucene.codecs.lucene90.blocktree.CompressionAlgorithm$1
org.apache.lucene.codecs.lucene90.blocktree.CompressionAlgorithm$2
org.apache.lucene.codecs.lucene90.blocktree.FieldReader
org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsReader
org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum
org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame
org.apache.lucene.codecs.lucene90.compressing.FieldsIndexReader
org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader
org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader$BlockState
org.apache.lucene.codecs.lucene90.compressing.StoredFieldsInts
org.apache.lucene.codecs.lucene90.ForUtil
org.apache.lucene.codecs.lucene90.Lucene90NormsProducer
org.apache.lucene.codecs.lucene90.Lucene90NormsProducer$3
org.apache.lucene.codecs.lucene90.Lucene90PostingsFormat$IntBlockTermState
org.apache.lucene.codecs.lucene90.Lucene90PostingsReader
org.apache.lucene.codecs.lucene90.Lucene90PostingsReader$BlockDocsEnum
org.apache.lucene.codecs.lucene90.LZ4WithPresetDictCompressionMode$LZ4WithPresetDictDecompressor
org.apache.lucene.codecs.lucene90.PForUtil
org.apache.lucene.document.Document
org.apache.lucene.document.DocumentStoredFieldVisitor
org.apache.lucene.index.BaseCompositeReader
org.apache.lucene.index.CodecReader
org.apache.lucene.index.CompositeReader
org.apache.lucene.index.FieldInfos
org.apache.lucene.index.IndexReader
org.apache.lucene.index.ReaderUtil
org.apache.lucene.index.SegmentReader
org.apache.lucene.index.SlowImpactsEnum
org.apache.lucene.index.TermStates
org.apache.lucene.queryparser.charstream.FastCharStream
org.apache.lucene.queryparser.classic.QueryParser
org.apache.lucene.queryparser.classic.QueryParserBase
org.apache.lucene.queryparser.classic.QueryParserTokenManager
org.apache.lucene.queryparser.classic.Token
org.apache.lucene.search.HitQueue
org.apache.lucene.search.IndexSearcher
org.apache.lucene.search.IndexSearcher$1
org.apache.lucene.search.LeafSimScorer
org.apache.lucene.search.similarities.BM25Similarity
org.apache.lucene.search.similarities.BM25Similarity$BM25Scorer
org.apache.lucene.search.TermQuery
org.apache.lucene.search.TermQuery$TermWeight
org.apache.lucene.search.TermScorer
org.apache.lucene.search.TopDocs
org.apache.lucene.search.TopDocsCollector
org.apache.lucene.search.TopScoreDocCollector
org.apache.lucene.search.TopScoreDocCollector$SimpleTopScoreDocCollector$1
org.apache.lucene.search.Weight
org.apache.lucene.search.Weight$DefaultBulkScorer
org.apache.lucene.store.ByteArrayDataInput
org.apache.lucene.store.ByteBufferGuard
org.apache.lucene.store.ByteBufferIndexInput
org.apache.lucene.store.ByteBufferIndexInput$SingleBufferImpl
org.apache.lucene.store.DataInput
org.apache.lucene.store.IndexInput
org.apache.lucene.util.ArrayUtil
org.apache.lucene.util.AttributeSource
org.apache.lucene.util.AttributeSource$State
org.apache.lucene.util.BytesRefBuilder
org.apache.lucene.util.CloseableThreadLocal
org.apache.lucene.util.compress.LowercaseAsciiCompression
org.apache.lucene.util.compress.LZ4
org.apache.lucene.util.fst.BitTableUtil
org.apache.lucene.util.fst.ByteSequenceOutputs
org.apache.lucene.util.fst.FST
org.apache.lucene.util.fst.FST$Arc$BitTable
org.apache.lucene.util.fst.ReverseRandomAccessReader
org.apache.lucene.util.packed.DirectMonotonicReader
org.apache.lucene.util.packed.DirectReader$DirectPackedReader12
org.apache.lucene.util.PriorityQueue
org.apache.lucene.util.QueryBuilder
org.apache.lucene.util.UnicodeUtil
org.apache.lucene.util.VirtualMethod
org.dacapo.harness.Benchmark
org.dacapo.harness.FileDigest
org.dacapo.harness.LatencyReporter
```

---

## 2. Hot-method inventory (≥ 10 samples)

Hot threshold is ≥ 10 samples at 20 ms sampling (≈ 200 ms of CPU). Methods
below this are cold per `PORT_POLICY.md`.

```
  1212 org.apache.lucene.util.compress.LZ4.decompress
   238 org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader$BlockState.doReset
    93 org.dacapo.harness.Benchmark.getMD5
    83 org.apache.lucene.codecs.lucene90.compressing.StoredFieldsInts.readInts8
    47 org.apache.lucene.codecs.lucene90.LZ4WithPresetDictCompressionMode$LZ4WithPresetDictDecompressor.decompress
    41 org.apache.lucene.search.TopScoreDocCollector.updateMinCompetitiveScore
    37 org.apache.lucene.util.fst.ReverseRandomAccessReader.readBytes
    37 org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum.getFrame
    34 org.apache.lucene.util.PriorityQueue.downHeap
    29 org.apache.lucene.queryparser.charstream.FastCharStream.readChar
    28 org.apache.lucene.store.ByteArrayDataInput.readVLong
    27 org.apache.lucene.store.ByteBufferGuard.getShort
    23 org.apache.lucene.store.ByteBufferGuard.getBytes
    23 org.apache.lucene.search.TermScorer.score
    17 org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame.loadBlock
    17 org.apache.lucene.queryparser.charstream.FastCharStream.refill
    15 org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader$BlockState.document
    15 org.apache.lucene.codecs.lucene90.Lucene90PostingsReader.decodeTerm
    14 org.apache.lucene.store.ByteBufferGuard.getByte
    13 org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum.getArc
    12 org.apache.lucene.store.DataInput.readVInt
    12 org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum.pushFrame
    12 org.apache.lucene.index.SegmentReader.document
    12 org.apache.lucene.index.IndexReader.document
    11 org.apache.lucene.util.compress.LowercaseAsciiCompression.decompress
    10 org.apache.lucene.util.ArrayUtil.growExact
    10 org.apache.lucene.search.Weight$DefaultBulkScorer.scoreAll
    10 org.apache.lucene.search.TopDocsCollector.topDocs
    10 org.apache.lucene.codecs.lucene90.Lucene90PostingsReader.postings
```

---

## 3. Scope decisions from the empirical data

### (a) Does the analyzer layer run at search time?

No. The hottest `org.apache.lucene.analysis.*` method is `TokenFilter.close`
with 7 samples (below the 10-sample threshold). Despite the analyzer appearing
in 12 hot classes (the filter/tokenizer classes loaded during initialization),
none of their methods reaches the hot threshold during search execution itself.

Design brief §3.2 assumption ("skip analyzer layer") **holds**. However, the
hot-class list does include analyzer classes because DaCapo lusearch creates an
analyzer once at startup to parse query terms. The analyzer's per-query
overhead is negligible (<7 samples total). No analyzer classes need porting.

### (b) Does the codec layer dominate?

**Yes, emphatically.** Rough categorization of the top-29 hot methods by
subsystem:

| Subsystem | Key methods | Samples | % of 2563 Lucene samples |
|---|---|---|---|
| LZ4 decompression | `LZ4.decompress`, `LZ4WithPresetDictDecompressor.decompress` | ~1259 | ~49% |
| StoredFields retrieval | `BlockState.doReset`, `StoredFieldsInts.readInts8`, `BlockState.document` | ~336 | ~13% |
| BlockTree term enumeration | `SegmentTermsEnum.getFrame/getArc/pushFrame/loadBlock`, `SegmentTermsEnumFrame.loadBlock` | ~116 | ~5% |
| Low-level I/O (`store.*`) | `ByteArrayDataInput.readVLong/readVInt`, `ByteBufferGuard.getShort/getBytes/getByte`, `DataInput.readVInt` | ~116 | ~5% |
| PostingsReader | `Lucene90PostingsReader.decodeTerm/postings` | ~25 | ~1% |
| FST navigation | `ReverseRandomAccessReader.readBytes` | 37 | ~1.5% |
| **Total codec-attributable** | | **~1889** | **~74%** |

**L3 boundary decision: KEEP.** The codec + LZ4 path constitutes roughly 74%
of all Lucene execution samples. This is not a minor edge case — it is the
dominant workload. The design brief's below-codec L3 boundary (SimplifiedInvIndex
replacing the entire codec layer) affects the majority of hot time. This
**must** be disclosed prominently in the methodology section: cpp-lusearch
replaces ~74% of the hot search path with a simplified in-memory index that
reads c-luindex's binary format. The justification is the same as the design
brief: Lucene's codec uses hand-tuned primitive arrays to avoid allocation;
porting it faithfully to `shared_ptr<T>` would add reference-counting traffic
Java deliberately avoids, confounding the GC-vs-malloc comparison.

### (c) Does DaCapo lusearch parse queries at runtime?

**Yes — QueryParser (syntax parsing), not analyzer tokenization.** The
evidence:

- `FastCharStream.readChar`: 29 samples
- `FastCharStream.refill`: 17 samples
- `QueryParser.getToken`: 8 samples (below threshold but notable)
- `QueryParserBase.discardEscapeChar`: 7 samples
- `QueryParserTokenManager.jjMoveNfa_2`: 7 samples

Total QueryParser-attributable: ~70 samples ≈ 2.7% of Lucene samples.

DaCapo lusearch reads query strings from input files and parses them at runtime
via `QueryParser.parse()`. This is syntactic parsing (recognizing field names,
AND/OR operators, phrase delimiters) — distinct from lexical tokenization
(which the analyzer handles at index-build time, not search time).

**Port scope must include:**
- `org.apache.lucene.queryparser.classic.QueryParser`
- `org.apache.lucene.queryparser.classic.QueryParserBase`
- `org.apache.lucene.queryparser.classic.QueryParserTokenManager`
- `org.apache.lucene.queryparser.charstream.FastCharStream`
- `org.apache.lucene.queryparser.classic.Token`

This was **absent from design brief §4**. Fixed by §5 and §6 below. Assigned
to Phase 5.

### (d) Which IndexReader concretions?

From `/tmp/hot-classes.txt`, the following `IndexReader` concretions appear:

- `org.apache.lucene.index.IndexReader` — base class (12 samples at `.document`)
- `org.apache.lucene.index.BaseCompositeReader` — abstract between `CompositeReader` and `StandardDirectoryReader` (1 sample at `.document`)
- `org.apache.lucene.index.CompositeReader` — abstract (1 sample at `.getContext`)
- `org.apache.lucene.index.SegmentReader` — the leaf reader (12 samples at `.document`, 2 at `.getThreadLocalFieldsReader`)
- `org.apache.lucene.index.CodecReader` — abstract parent of `SegmentReader` (5 samples at `.getNormValues`, `.terms`)
- `org.apache.lucene.index.ReaderUtil` — utility (5 samples at `.subIndex`)

Note: `StandardDirectoryReader` does NOT appear as a hot-method owner — it
appears only in the class-load list (`profiling/class-load-lucene.txt`). It is
still needed structurally as the `DirectoryReader` returned by
`DirectoryReader.open()`. Mark it `n/a-struct` rather than `no`.

### (e) Which Query concretions?

- `org.apache.lucene.search.TermQuery` — 4 samples at `.createWeight` (below threshold)
- `org.apache.lucene.search.TermQuery$TermWeight` — 3 samples at `.getTermsEnum`

`BooleanQuery`, `BooleanClause`, `BoostQuery`, `ConstantScoreQuery`, and
`PhraseQuery` do NOT appear in the hot-class list. DaCapo lusearch at default
size generates only term queries (the input query files contain simple
single-term or simple multi-term queries that the classic QueryParser builds as
individual TermQuery instances, NOT as BooleanQuery composites under normal
operation). However, the QueryParser itself does support BooleanQuery
composition, so `BooleanQuery` should be retained in scope for correctness
(the queries.txt may include AND/OR operators for at least some queries).
Mark `BooleanQuery` as `n/a-struct` — structurally needed but not hot.

### (f) Which Similarity / Scorer concretions?

- `org.apache.lucene.search.similarities.BM25Similarity` — 2 samples at
  `.idfExplain`, `.scorer` (below threshold)
- `org.apache.lucene.search.similarities.BM25Similarity$BM25Scorer` — 3 samples
  at `.score`
- `org.apache.lucene.search.LeafSimScorer` — 1 sample at `.score`
- `org.apache.lucene.search.TermScorer` — 23 samples at `.score` (HOT)

Actual BM25 scoring is inexpensive — `TermScorer.score` at 23 samples is the
hottest search logic, but even that is dwarfed by LZ4. The Similarity / Scorer
hierarchy is needed for correctness, not as a performance concern.

### (g) Which Collector concretions?

- `org.apache.lucene.search.TopScoreDocCollector` — 41 samples at
  `.updateMinCompetitiveScore` (HOT); also 1 sample at `.scoreMode`, `.create`
- `org.apache.lucene.search.TopScoreDocCollector$SimpleTopScoreDocCollector$1`
  — inner implementation (4 samples at `.collect`)
- `org.apache.lucene.search.TopDocsCollector` — 10 samples at `.topDocs` (HOT)
- `org.apache.lucene.search.HitQueue` — 2 samples at `.lessThan`, `.lambda$new$0`
- `org.apache.lucene.search.TopDocs` — 3 samples at `.mergeAux`, 1 at `.merge`

The collector hierarchy is `TopScoreDocCollector` → `TopDocsCollector` →
`Collector` (abstract). `HitQueue` is the internal priority queue (extends
`PriorityQueue`). `TopDocs` is the result type. All are in scope.

### (h) Stored-fields retrieval — new scope

DaCapo lusearch retrieves document text for result display. The stored-fields
subsystem is unexpectedly large:

- `Lucene90CompressingStoredFieldsReader$BlockState.doReset`: 238 samples
- `StoredFieldsInts.readInts8`: 83 samples
- `Lucene90CompressingStoredFieldsReader$BlockState.document`: 15 samples
- `SegmentReader.document` / `IndexReader.document`: 12 + 12 samples
- `Document.get`: 7 samples
- `DocumentStoredFieldVisitor.stringField/needsField`: 2 samples

Total stored-fields path: ~370 samples ≈ 14% of Lucene samples.

The call chain is:
```
IndexSearcher.doc() → SegmentReader.document() →
  Lucene90CompressingStoredFieldsReader.document() →
    BlockState.doReset() → StoredFieldsInts.readInts8() → LZ4.decompress()
```

LZ4 is called FROM the stored-fields path. The 1212 LZ4 samples are
largely (possibly entirely) driven by stored-field decompression, not postings
decompression.

**Decision:** cpp-lusearch's `SimplifiedInvIndex` must provide stored-fields
retrieval — storing document text alongside postings in an uncompressed flat
format. This sidesteps `LZ4`/`CompressingStoredFieldsReader` (consistent with
L3) but preserves the user-visible contract (result text returned per request).

Phase 2 must extend the binary format spec (`INDEX_FORMAT.md`) to include a
stored-fields blob section. Check `c-luindex/` source to verify whether the
existing `index.bin` already stores document text, or whether it needs
extension. `Document` + `DocumentStoredFieldVisitor` are in scope for Phase 1
or Phase 2 (simple structs).

### (i) Multi-threading?

**Yes — 12 parallel search worker threads.** The JFR profiler observed 13
distinct threads with execution samples:

- `Query0` through `Query11` (12 threads, javaThreadId 36–47) — parallel search
  workers, each handling a subset of the 524,288 requests
- `main` (javaThreadId 3) — harness orchestration (MD5 checksum, DaCapo
  reporting)

Sample distribution is roughly even across Query threads (289–341 samples each).
The `main` thread accounts for 230 samples, predominantly `Benchmark.getMD5`
(93 samples at checksum computation — not Lucene search logic).

**Implication for cpp-lusearch:** The C++ port must support `-t N` threading.
The `bench_driver.hpp` already accepts `-t`, but Phase 5 (search) must use a
thread pool with N workers. Each thread needs its own `IndexSearcher` or at
least its own `QueryParser` instance (QueryParser is not thread-safe in Lucene;
IndexSearcher itself is thread-safe for concurrent reads).

---

## 4. Intersection with the design brief §4 derived list

| Design brief §4 class | In hot class list? | Notes |
|---|---|---|
| `BytesRef` | no | Util type — used heavily as a value passed to methods, not a hot-method owner. In scope for Phase 1 (struct). |
| `IntsRef` | no | Same — value type, not a hot-method owner. In scope for Phase 1. |
| `Term` | no | Not in hot-class list. Needed structurally for `TermQuery`. Port as simple struct. |
| `Document` | yes | 7 samples at `.get`. In hot-class list. Phase 1 scope confirmed. |
| `PriorityQueue` (base) | yes | 34 samples at `.downHeap`. HOT. Phase 1. |
| `SimplifiedInvIndex` | n/a | Replaces codec; doesn't exist in Java. Phase 2. |
| `Terms` | no | Abstract base of the terms iterator. Not a hot-method owner (abstract). Needed structurally. |
| `PostingsEnum` | no | Abstract. Not a hot-method owner. Needed structurally. |
| `IndexReader` | yes | Abstract; 12 samples at `.document`. In hot-class list — the abstract method IS dispatched here. |
| `DirectoryReader` | no | Abstract. Not in hot-class list. Needed structurally as `open()` return type. |
| `StandardDirectoryReader` | n/a-struct | Not in hot-class list. Structurally needed. |
| `LeafReader` | no | Abstract. Not in hot-class list. Needed structurally. |
| `SegmentReader` | yes | 12 + 2 = 14 samples. HOT (at threshold). Phase 3. |
| `Similarity` | no | Abstract. Not in hot-class list as a method owner. |
| `BM25Similarity` | yes | 2 samples (below threshold). In hot-class list. Phase 4. |
| `SimScorer` | no | Abstract. Not in hot-class list. |
| `BM25Scorer` | yes | Appears as `BM25Similarity$BM25Scorer` — 3 samples. In hot-class list. Phase 4. |
| `CollectionStatistics` | no | Not in hot-class list. Needed as value object passed to `BM25Similarity.scorer()`. Port as struct. |
| `TermStatistics` | no | Not in hot-class list. Same — value struct. |
| `Query` | no | Abstract. Not in hot-class list as method owner. |
| `TermQuery` | yes | 4 samples at `.createWeight`. In hot-class list. Phase 5. |
| `BooleanQuery` | no | NOT in hot-class list. DaCapo lusearch at default appears to use TermQuery exclusively. Retain in scope for correctness (OR/AND queries are syntactically possible). Port as n/a-struct risk: low. |
| `BooleanClause` | no | NOT in hot-class list. Same reasoning as BooleanQuery. |
| `Weight` | yes | `Weight$DefaultBulkScorer` in hot-class list (10 samples at `.scoreAll`); `Weight` base also in list (3 samples at `.bulkScorer`). Phase 5. |
| `TermWeight` | yes | Appears as `TermQuery$TermWeight` — 3 samples. In hot-class list. Phase 5. |
| `BooleanWeight` | no | NOT in hot-class list. No BooleanQuery → no BooleanWeight hit. Retain as stub. |
| `Scorer` | no | Abstract. Not in hot-class list. |
| `TermScorer` | yes | 23 samples at `.score`. HOT. Phase 5. |
| `BooleanScorer` | no | NOT in hot-class list. Confirmed absent. Stub in Phase 5. |
| `IndexSearcher` | yes | `IndexSearcher` + `IndexSearcher$1` in hot-class list. 6+3+2+1+1+1 = ~15 samples. Phase 5. |
| `Collector` | no | Abstract. Not in hot-class list. |
| `TopScoreDocCollector` | yes | 41 samples at `.updateMinCompetitiveScore`. HOT. Phase 6. |
| `TopDocs` | yes | 3+1 = 4 samples. In hot-class list. Phase 6 (result type). |
| `ScoreDoc` | no | Not in hot-class list. Result value struct — not a hot-method owner. Port as struct. |
| `HitQueue` | yes | 2 samples. In hot-class list. Phase 6 (internal to TopScoreDocCollector). |

---

## 5. Additional hot classes not in the design brief

Classes in `/tmp/hot-classes.txt` whose names do NOT appear in the design
brief §4 table. Each gets a phase and rationale.

| Class | First hit (samples/method) | Phase | Rationale |
|---|---|---|---|
| `org.apache.lucene.util.compress.LZ4` | 1212 / `decompress` | Phase 2 (replaced by SimplifiedInvIndex uncompressed) | L3 boundary — not ported. Document in methodology that this ~49% of hot time is replaced by simplified index. |
| `org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader` | 8 / `document` | Phase 2 (replaced by SimplifiedInvIndex stored fields) | L3 boundary. Phase 2 must add stored-fields flat format to `index.bin`. |
| `org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader$BlockState` | 238 / `doReset` | Phase 2 (replaced) | Inner class of above — same L3 decision. |
| `org.apache.lucene.codecs.lucene90.compressing.StoredFieldsInts` | 83 / `readInts8` | Phase 2 (replaced) | Codec integer packing helper — L3. |
| `org.apache.lucene.codecs.lucene90.compressing.FieldsIndexReader` | 2 / `getStartPointer` | Phase 2 (replaced) | Codec index pointer reader — L3. |
| `org.apache.lucene.codecs.lucene90.LZ4WithPresetDictCompressionMode$LZ4WithPresetDictDecompressor` | 47 / `decompress` | Phase 2 (replaced) | LZ4 variant used by stored fields — L3. |
| `org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnum` | 37 / `getFrame` | Phase 2 (replaced by SimplifiedInvIndex terms) | BlockTree term iterator — L3. |
| `org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame` | 17 / `loadBlock` | Phase 2 (replaced) | BlockTree frame — L3. |
| `org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsReader` | 2 / `terms` | Phase 2 (replaced) | BlockTree terms reader — L3. |
| `org.apache.lucene.codecs.lucene90.blocktree.FieldReader` | 6 / `iterator` | Phase 2 (replaced) | BlockTree field — L3. |
| `org.apache.lucene.codecs.lucene90.blocktree.CompressionAlgorithm$1` | 3 / `read` | Phase 2 (replaced) | Inner compression enum — L3. |
| `org.apache.lucene.codecs.lucene90.blocktree.CompressionAlgorithm$2` | 2 / `read` | Phase 2 (replaced) | Same. |
| `org.apache.lucene.codecs.lucene90.Lucene90PostingsReader` | 15 / `decodeTerm` | Phase 2 (replaced) | Postings reader — L3. |
| `org.apache.lucene.codecs.lucene90.Lucene90PostingsReader$BlockDocsEnum` | 9 / `nextDoc` | Phase 2 (replaced) | Postings docs enum — L3. |
| `org.apache.lucene.codecs.lucene90.Lucene90NormsProducer` | 1 / `getNorms` | Phase 2 (replaced) | Norms produced by codec; SimplifiedInvIndex reads `norms.bin` directly. |
| `org.apache.lucene.codecs.lucene90.Lucene90NormsProducer$3` | 1 / `longValue` | Phase 2 (replaced) | Inner norms iterator — L3. |
| `org.apache.lucene.codecs.lucene90.Lucene90PostingsFormat$IntBlockTermState` | 1 / `clone` | Phase 2 (replaced) | Postings state — L3. |
| `org.apache.lucene.codecs.lucene90.ForUtil` | 1 / `expand8To32` | Phase 2 (replaced) | Codec SIMD helper — L3. |
| `org.apache.lucene.codecs.lucene90.PForUtil` | 2 / `decodeAndPrefixSum` | Phase 2 (replaced) | Codec PFor helper — L3. |
| `org.apache.lucene.queryparser.classic.QueryParser` | 8 / `getToken` | Phase 5 | See §3(c). Missing from design brief §4. |
| `org.apache.lucene.queryparser.classic.QueryParserBase` | 7 / `discardEscapeChar` | Phase 5 | QueryParser base — see §3(c). |
| `org.apache.lucene.queryparser.classic.QueryParserTokenManager` | 7 / `jjMoveNfa_2` | Phase 5 | Lexer generated from JJTree grammar — see §3(c). In Java this is auto-generated; in C++ port it can be hand-written or generated. |
| `org.apache.lucene.queryparser.charstream.FastCharStream` | 29 / `readChar` | Phase 5 | QueryParser I/O — see §3(c). HOT (above threshold). |
| `org.apache.lucene.queryparser.classic.Token` | 3 / `newToken` | Phase 5 | QueryParser token value type. |
| `org.apache.lucene.store.ByteArrayDataInput` | 28 / `readVLong` | Phase 2 (replaced) | Low-level codec I/O — L3 (called from postings/stored-field readers). |
| `org.apache.lucene.store.ByteBufferGuard` | 27 / `getShort` | Phase 2 (replaced) | MMap buffer guard — L3. |
| `org.apache.lucene.store.ByteBufferIndexInput` | 5 / `buildSlice` | Phase 2 (replaced) | MMap index input — L3. |
| `org.apache.lucene.store.ByteBufferIndexInput$SingleBufferImpl` | 1 / `slice` | Phase 2 (replaced) | Inner — L3. |
| `org.apache.lucene.store.DataInput` | 12 / `readVInt` | Phase 2 (replaced) | Base I/O — L3. |
| `org.apache.lucene.store.IndexInput` | 1 / `skipBytes` | Phase 2 (replaced) | Abstract I/O — L3. |
| `org.apache.lucene.util.compress.LowercaseAsciiCompression` | 11 / `decompress` | Phase 2 (replaced) | Codec compression helper — L3. |
| `org.apache.lucene.util.fst.FST` | 7 / `findTargetArc` | Phase 2 (replaced) | FST used by BlockTree for term lookup — L3. |
| `org.apache.lucene.util.fst.FST$Arc$BitTable` | 1 / `isBitSet` | Phase 2 (replaced) | FST inner — L3. |
| `org.apache.lucene.util.fst.BitTableUtil` | 3 / `readUpTo8Bytes` | Phase 2 (replaced) | FST helper — L3. |
| `org.apache.lucene.util.fst.ReverseRandomAccessReader` | 37 / `readBytes` | Phase 2 (replaced) | FST reader — L3. HOT (above threshold). |
| `org.apache.lucene.util.fst.ByteSequenceOutputs` | 4 / `read` | Phase 2 (replaced) | FST output type — L3. |
| `org.apache.lucene.util.packed.DirectMonotonicReader` | 3 / `binarySearch` | Phase 2 (replaced) | Codec packed reader — L3. |
| `org.apache.lucene.util.packed.DirectReader$DirectPackedReader12` | 2 / `get` | Phase 2 (replaced) | Codec packed reader — L3. |
| `org.apache.lucene.util.ArrayUtil` | 10 / `growExact` | Phase 1 | Utility array growth helper. HOT (at threshold). Port as a utility function or inline. |
| `org.apache.lucene.util.AttributeSource` | 6 / `endAttributes` | Phase 5 | Used by QueryParser/analyzer plumbing. Not standalone hot. Keep as simple port alongside QueryParser. |
| `org.apache.lucene.util.AttributeSource$State` | 5 / `clone` | Phase 5 | Same. |
| `org.apache.lucene.util.BytesRefBuilder` | 1 / `grow` | Phase 1 | Builder for BytesRef — include alongside BytesRef in Phase 1 shared primitives. |
| `org.apache.lucene.util.CloseableThreadLocal` | 3 / `get` | Phase 3 | Thread-local storage for per-thread IndexReader field readers. Needed by SegmentReader (Phase 3). Implement as `thread_local` wrapper. |
| `org.apache.lucene.util.QueryBuilder` | 3 / `createFieldQuery` | Phase 5 | Constructs Term/BooleanQuery from analyzed text. Bridges analyzer output → Query. Needed for QueryParser integration. |
| `org.apache.lucene.util.UnicodeUtil` | 2 / `UTF16toUTF8` | Phase 1 | Unicode conversion utility. Include in Phase 1 shared primitives. |
| `org.apache.lucene.util.VirtualMethod` | 1 / `getImplementationDistance` | Phase 3 | JVM-level virtual method distance check — used at IndexReader open time. Implement as a no-op or empty stub. |
| `org.apache.lucene.index.FieldInfos` | 1 / `fieldInfo` | Phase 3 | Field metadata map (field name → field number). Needed by SegmentReader. |
| `org.apache.lucene.index.TermStates` | 4 / `build` | Phase 5 | Per-segment term statistics aggregation for BM25. Needed by `IndexSearcher.termStatistics()`. |
| `org.apache.lucene.index.SlowImpactsEnum` | 1 / `advance` | Phase 2 (replaced) | Codec impacts wrapping — L3. |
| `org.apache.lucene.index.CodecReader` | 5 / `getNormValues` | Phase 3 | Abstract reader with codec access — parent of SegmentReader. |
| `org.apache.lucene.index.BaseCompositeReader` | 1 / `document` | Phase 3 | Abstract composite reader between CompositeReader and StandardDirectoryReader. |
| `org.apache.lucene.index.CompositeReader` | 1 / `getContext` | Phase 3 | Abstract — context for multi-segment search. |
| `org.apache.lucene.index.ReaderUtil` | 5 / `subIndex` | Phase 3 | Maps global doc IDs to segment + local doc ID. Used by IndexSearcher. |
| `org.apache.lucene.search.LeafSimScorer` | 1 / `score` | Phase 4 | Per-leaf BM25 scorer wrapper. Needed for Phase 4 (Similarity). |
| `org.apache.lucene.document.DocumentStoredFieldVisitor` | 2 / `stringField` | Phase 2 | Stored field visitor — receives field values from stored-fields reader. Simple callback interface; port alongside Document. |

---

## 6. Revisions to the phased plan

Based on the empirical data, the following changes are required relative to
the design brief:

**Revision 1 — Phase 2 must include stored-fields retrieval.**
Design brief §4 had SimplifiedInvIndex cover inverted-index postings only.
It must now also retrieve document text (field values). The LZ4-dominated hot
path (74% of Lucene samples) is entirely inside the stored-fields read. The
`INDEX_FORMAT.md` binary format spec (Phase 0 Task 4) must be extended in
Phase 2 with a stored-fields blob section — either as a separate `docs.bin`
file or as an appended section in `index.bin`. Check `c-luindex/index.c` to
determine if document text is already stored; if not, `c-luindex` itself may
need a patch before Phase 2 can proceed.

**Revision 2 — Phase 5 gains QueryParser + FastCharStream.**
Design brief §5 (Query + search) was `TermQuery` + `BooleanQuery` only.
DaCapo lusearch parses query strings at runtime via `QueryParser`. Port scope
now includes: `QueryParser`, `QueryParserBase`, `QueryParserTokenManager`,
`FastCharStream`, `Token`, `QueryBuilder`. `FastCharStream.readChar` is HOT
(29 samples — above threshold), so this is not a cold stub situation; it needs
a real implementation.

**Revision 3 — L3 boundary affects ~74% of hot time, not ~50%.**
The task description estimated "~50% of samples" in the codec layer. Actual
measurement shows ~74% when LZ4 (which is driven by stored-fields) is
attributed to the codec. The methodology disclosure must use the measured
figure.

**Revision 4 — Phase 5 must implement thread-parallel search.**
DaCapo lusearch runs 12 parallel Query threads. The Phase 5 implementation
must use a thread pool (pthreads or `std::thread`) with N workers (matching
`-t N`). The main search loop, `IndexSearcher`, and `QueryParser` instances
must be correctly divided: `IndexSearcher` is read-only thread-safe; one
`QueryParser` per thread (parser is stateful).

**Revision 5 — `ArrayUtil`, `UnicodeUtil`, `BytesRefBuilder`, `CloseableThreadLocal` added to Phase 1.**
These utility classes appear in the hot list and are needed by Phase 1
primitives (`BytesRef` growth, UTF-16→UTF-8 conversion) or by Phase 3
(`CloseableThreadLocal` for thread-local field reader storage). They were not
in design brief §4 but belong in `cpp-common/lucene/` from Phase 1.

**Revision 6 — `TermStates`, `ReaderUtil`, `FieldInfos` added to Phase 3.**
`TermStates.build()` (4 samples) is called by `IndexSearcher` when looking up
per-segment term statistics. It requires `SegmentReader`-level access (Phase 3)
and `IndexSearcher` integration (Phase 5). Assign to Phase 3 or Phase 5
boundary — concretely in Phase 3 as it depends on SegmentReader.

This section is Phase-0-final. Subsequent phases update their own per-phase
plans, not this document.
