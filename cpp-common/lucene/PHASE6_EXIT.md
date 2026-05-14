# Phase 6 Exit Summary

**Status:** green. Phase 6 exit gate is **byte-identical** against Java's StandardAnalyzer reference dump. Total ctest: **81/81**.

Implementation plan: `docs/superpowers/plans/2026-04-26-cpp-luindex-phase-6-analyzer-chain.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.6

## Goal

Port Apache Lucene 9.7.0's analyzer chain (StandardAnalyzer + StandardTokenizer + LowerCaseFilter) plus the `AttributeSource` attribute machinery to C++17, replacing Phase 5's `WhitespaceAnalyzer` stub. Tokenization output matches Java's `StandardAnalyzer` byte-for-byte.

## Scope delivered (Tasks 1-15)

| Task | Artifact | Commit |
|------|---------|--------|
| 1+2 | `util/{Attribute,AttributeReflector}.hpp`, `util/AttributeImpl.{hpp,cpp}`, `util/AttributeFactory.{hpp,cpp}` — markers + DefaultAttributeFactory with type_index registry | 55be357 |
| 3 | `util/AttributeSource.{hpp,cpp}` — bag of attributes; one impl can satisfy multiple interfaces (sharing) | 67777f7 |
| 4 | `analysis/{TokenStream,Tokenizer,TokenFilter}.{hpp,cpp}` — TokenStream now extends AttributeSource. Phase 5 callers (Field, WhitespaceAnalyzer, IndexingChain) migrated to attribute-based API. **Phase 5 exit gate continued to pass.** | 582adfa |
| 5-8 | `analysis/tokenattributes/{CharTerm,Offset,PositionIncrement,Type}Attribute(+Impl).{hpp,cpp}` + `PackedTokenAttributeImpl.{hpp,cpp}` — DEFAULT factory maps all 4 token-attribute interfaces to the unified PackedTokenAttributeImpl | 42a8c0d |
| 9 | `analysis/CharacterUtils.{hpp,cpp}` — UTF-16 surrogate-pair handling + UTF-8 → UTF-16 buffer fill | 982659a |
| 10 | `analysis/standard/StandardTokenizerImpl.{hpp,cpp}` + `_tables.hpp` — JFlex state machine. Tables and state-machine code copied byte-for-byte from `c-luindex/std_tokenizer_impl.{c,h,_tables.h}` (which was already equivalence-tested against Java) | 5080dfa |
| 11 | `analysis/standard/StandardTokenizer.{hpp,cpp}` — wraps the impl with attribute output (CharTermAttribute, OffsetAttribute, PositionIncrementAttribute, TypeAttribute), UTF-16 → UTF-8 transcoding for term bytes | 213e221 |
| 12+13 | `analysis/LowerCaseFilter.{hpp,cpp}` (ASCII-only fast path) + `analysis/standard/StandardAnalyzer.{hpp,cpp}` (Tokenizer + LowerCaseFilter chain) | f6bf493 |
| 14 | `test_standard_analyzer_dump_main.cpp` + `test_fixtures/{shakespeare_snippet.txt, shakespeare_snippet_tokens.txt, DumpTokens.java}` — **EXIT GATE.** 30-line ASCII fixture (Shakespeare-like phrases in title\tdate\tbody TSV format), 226 tokens; cpp output diffs cleanly against Java reference | 3e071a3 |
| 15 | `PHASE6_EXIT.md` + `make test-cpp-lucene-phase6` umbrella target | (this commit) |

## Tests passing

`make test-cpp-lucene-phase6` builds and runs the Phase 6 unit/integration tests:

- `cpp_common_lucene_attribute_factory`
- `cpp_common_lucene_attribute_source`
- `cpp_common_lucene_packed_token_attribute_impl`
- `cpp_common_lucene_character_utils`
- `cpp_common_lucene_standard_tokenizer`
- `cpp_common_lucene_standard_analyzer`
- `cpp_common_lucene_standard_analyzer_dump` — **the exit gate (byte-identical diff against Java)**

Full `ctest -R '^cpp_(common_lucene|lusearch)_'` reports **81/81** across Phases 1+2+3+4+5+6.

## Phase 6 exit criterion (per design spec §6.6)

1. **Phase 1+2+3+4+5 unit tests still pass** — yes. 74 pre-existing tests green; the Phase 5 exit gate `documents_writer_flush` still passes after the TokenStream upgrade.
2. **All Phase 6 unit tests pass** — yes. 7 new tests green.
3. **`test_standard_tokenizer` green** — basic tokenization scenarios.
4. **`test_standard_analyzer_dump` green (THE EXIT GATE)** — `cpp test_standard_analyzer_dump shakespeare_snippet.txt | diff - shakespeare_snippet_tokens.txt` produces empty diff. Tokens, positions, offsets, types match Java exactly across 226 tokens.

## Bug fixed during Phase 6

- **PackedTokenAttributeImpl static-init registrar** wasn't being pulled from the static archive — the linker only includes `.o` files that satisfy undefined symbols. Forced inclusion with a `static PackedTokenAttributeImplForceLink` object in `TokenStream.cpp` that references PackedTokenAttributeImpl at program start. Without this fix, `AttributeSource::addAttribute<CharTermAttribute>()` would fail with "no impl registered" at runtime.

## Known follow-ups / deferred

- **LowerCaseFilter is ASCII-only.** Bytes 0x41–0x5A → 0x61–0x7A; everything else passes through. This is sufficient for the Shakespeare fixture (pure ASCII) and for DaCapo's `enwiki-*.txt` corpus which is predominantly ASCII. If a future test introduces Unicode-letter input, the cpp dump will diverge from Java's Unicode-aware `Character.toLowerCase`. Phase 7+ may upgrade to Unicode tables.
- **AttributeSource state save/restore** (captureState / restoreState) is stubbed (throws). No DaCapo filter exercises this; if Phase 7's IndexWriter machinery does, we'll need to flesh it out.
- **CharFilter chain** — out of scope. DaCapo's `StandardAnalyzer()` constructor doesn't use CharFilters.
- **StopwordAnalyzerBase** — Java's `new StandardAnalyzer()` (no-arg) uses an empty stopword set. The cpp port matches that — no stopword filtering.
- **Streaming UTF-8 → UTF-16** — Phase 6's StandardTokenizer reads the entire input into a UTF-16 buffer at `reset()` time (not streaming). Fine for the Shakespeare fixture and for DaCapo doc-by-doc indexing. Phase 7+ may upgrade if needed.
- **Non-BMP code points** in StandardTokenizer's UTF-8 → UTF-16 transcode and back: untested. The Shakespeare fixture is pure ASCII. If a fixture contains emoji etc., divergence may surface.

## Phase 7 starting point (per design spec §6.7)

With Phase 6 complete, the cpp port has the full Lucene class graph for indexing: codec readers (Phase 2) + read-side stack (Phase 3) + codec writers (Phase 4) + indexing chain (Phase 5) + analyzers (Phase 6). Phase 7 wraps these with the user-facing `IndexWriter`:

- `IndexWriter`, `IndexWriterConfig` (Phase 5 has stub) → user-facing `addDocument()`/`commit()`/`close()`.
- `MergePolicy` abstract, `NoMergePolicy` (DaCapo's choice), `TieredMergePolicy` stub.
- `MergeScheduler`, `SerialMergeScheduler`.
- `IndexFileDeleter`, `BufferedUpdatesStream` (delete scaffolding; no deletes actually run).
- `DirectoryReader.open(IndexWriter)` near-real-time visibility path.
- Phase 7 exit: `IndexWriter` can `addDocument` + `commit` + `close`. Reading back via cpp-lusearch (Phase 3 path) produces expected search results on a small corpus.

After Phase 7, Phase 8 ports `cpp-luindex/main.cpp` (DaCapo Luindex driver), and Phase 9 runs the four-way equivalence gate (Java/Java ≡ Java/cpp ≡ cpp/Java ≡ cpp/cpp).

## Files added (Phase 6)

```
cpp-common/lucene/util/Attribute.hpp                          (T1)
cpp-common/lucene/util/AttributeReflector.hpp                 (T1)
cpp-common/lucene/util/AttributeImpl.{hpp,cpp}                (T1)
cpp-common/lucene/util/AttributeFactory.{hpp,cpp}             (T2)
cpp-common/lucene/util/AttributeSource.{hpp,cpp}              (T3)
cpp-common/lucene/analysis/Tokenizer.{hpp,cpp}                (T4)
cpp-common/lucene/analysis/TokenFilter.{hpp,cpp}              (T4)
cpp-common/lucene/analysis/CharacterUtils.{hpp,cpp}           (T9)
cpp-common/lucene/analysis/LowerCaseFilter.{hpp,cpp}          (T12)
cpp-common/lucene/analysis/tokenattributes/CharTermAttribute.hpp           (T5)
cpp-common/lucene/analysis/tokenattributes/CharTermAttributeImpl.{hpp,cpp} (T5)
cpp-common/lucene/analysis/tokenattributes/OffsetAttribute.hpp             (T6)
cpp-common/lucene/analysis/tokenattributes/OffsetAttributeImpl.{hpp,cpp}   (T6)
cpp-common/lucene/analysis/tokenattributes/PositionIncrementAttribute.hpp  (T7)
cpp-common/lucene/analysis/tokenattributes/PositionIncrementAttributeImpl.{hpp,cpp} (T7)
cpp-common/lucene/analysis/tokenattributes/TypeAttribute.hpp               (T8)
cpp-common/lucene/analysis/tokenattributes/TypeAttributeImpl.{hpp,cpp}     (T8)
cpp-common/lucene/analysis/tokenattributes/PackedTokenAttributeImpl.{hpp,cpp} (T8)
cpp-common/lucene/analysis/standard/StandardTokenizerImpl.{hpp,cpp}        (T10)
cpp-common/lucene/analysis/standard/StandardTokenizerImpl_tables.hpp       (T10)
cpp-common/lucene/analysis/standard/StandardTokenizer.{hpp,cpp}            (T11)
cpp-common/lucene/analysis/standard/StandardAnalyzer.{hpp,cpp}             (T13)
```

Modified (Phase 5 → 6 migration):
- `cpp-common/lucene/analysis/TokenStream.{hpp,cpp}` — now extends AttributeSource.
- `cpp-common/lucene/analysis/WhitespaceAnalyzer.{hpp,cpp}` — rebuilt on attributes.
- `cpp-common/lucene/document/Field.cpp` — StringTokenStream rebuilt on attributes.
- `cpp-common/lucene/index/IndexingChain.cpp` — invert loop reads via getAttribute<>().

Tests added:
```
test_attribute_factory_main.cpp
test_attribute_source_main.cpp
test_packed_token_attribute_impl_main.cpp
test_character_utils_main.cpp
test_standard_tokenizer_main.cpp
test_standard_analyzer_main.cpp
test_standard_analyzer_dump_main.cpp     (EXIT GATE)
```

Fixtures committed:
```
test_fixtures/shakespeare_snippet.txt          (~30 lines, ASCII, title\tdate\tbody)
test_fixtures/shakespeare_snippet_tokens.txt   (Java reference dump, 226 tokens)
test_fixtures/DumpTokens.java                  (Java helper to regenerate)
```

## Commit history (Phase 6)

```
3e071a3 cpp-common/lucene: Phase 6 exit gate — StandardAnalyzer dump byte-identical to Java (Phase 6 Task 14)
f6bf493 cpp-common/lucene/analysis: LowerCaseFilter + StandardAnalyzer (Phase 6 Tasks 12-13)
213e221 cpp-common/lucene/analysis/standard: StandardTokenizer (Phase 6 Task 11)
5080dfa cpp-common/lucene/analysis/standard: StandardTokenizerImpl + tables (Phase 6 Task 10)
982659a cpp-common/lucene/analysis: CharacterUtils (Phase 6 Task 9)
582adfa cpp-common/lucene/analysis: TokenStream upgrade + Tokenizer + TokenFilter (Phase 6 Task 4)
42a8c0d cpp-common/lucene/analysis/tokenattributes: 4 token attributes + PackedTokenAttributeImpl (Phase 6 Tasks 5-8)
67777f7 cpp-common/lucene/util: AttributeSource (Phase 6 Task 3)
55be357 cpp-common/lucene/util: Attribute + AttributeImpl + AttributeFactory (Phase 6 Tasks 1-2)
89cfc80 plan(cpp-luindex-phase-6): Analyzer chain (StandardAnalyzer + AttributeSource)
```
