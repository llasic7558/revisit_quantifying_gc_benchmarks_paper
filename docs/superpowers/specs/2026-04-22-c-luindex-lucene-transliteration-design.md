# c-luindex — Transliterate Lucene's Tokenization Stack

**Date:** 2026-04-22
**Scope:** `benchmarks/c-luindex`
**Goal:** Replace the hand-ported UAX#29 tokenizer with a direct, line-for-line C transliteration of Lucene 9.7.0's `StandardAnalyzer` tokenization stack — scanner, filter, and attribute objects — so that (a) token output is byte-identical to Java Lucene by construction and (b) the allocation shape during tokenization mirrors Java's.

## Motivation

The current `c-luindex/tokenizer.c` is a hand-written UAX#29 word-segmentation port that uses ICU for Unicode property lookups. Its header claims "byte-identical tokens to Lucene's JFlex-generated scanner," and the fidelity scorecard records a "100% terms" match, but there is no automated test that diffs tokens against Java Lucene. Output correctness is asserted, not proven.

More importantly, the current tokenizer does not match Java's *allocation shape*. `tokenize()` returns a fully materialized `TokenList` with one `strdup`'d C string per token. Java Lucene does the opposite: attribute objects are allocated once per token stream and mutated in place across every token, with zero per-token heap activity. Because the Hertz & Berger replication compares GC vs explicit malloc/free at whole-program granularity, a tokenizer that over-allocates relative to Java biases the comparison.

Transliterating the Java stack directly gives us both correctness (provable by diff) and allocation fidelity (by construction).

## Scope

### Files transliterated from Lucene 9.7.0

| Java file | C target | Role |
|---|---|---|
| `StandardTokenizerImpl.java` (JFlex-generated) | `std_tokenizer_impl.{h,c}` | Scanner state tables + `getNextToken()` |
| `StandardTokenizer.java` | `std_tokenizer.{h,c}` | Scanner wrapper; owns attributes; `incrementToken()` |
| `LowerCaseFilter.java` | `lowercase_filter.{h,c}` | Lowercases `termAtt` in place |
| `CharTermAttributeImpl.java` | `char_term_attr.{h,c}` | Growable `uint16_t[]` buffer per term |
| `OffsetAttributeImpl.java` | `offset_attr.{h,c}` | start/end offsets |
| `TypeAttributeImpl.java` | `type_attr.{h,c}` | Token type string |
| `PositionIncrementAttributeImpl.java` | `posinc_attr.{h,c}` | Position increment |
| `StandardAnalyzer.java` | `std_analyzer.{h,c}` | Chain factory |

### Files simplified rather than transliterated

- `TokenStream`, `Tokenizer`, `TokenFilter` abstract classes → single `TokenStream` struct with function pointers for `increment_token`, `reset`, `end`, `close`.
- `AttributeSource`, `AttributeFactory`, reflective attribute lookup → flat struct fields. Each filter/tokenizer holds direct pointers to the attributes it cares about. Same allocated objects, no reflection.

### Out of scope

- `IndexWriter`, `BytesRefHash`, posting/index internals. `index.c` is only rewired enough to consume the new token stream.
- `CloseableThreadLocal`-based `TokenStreamComponents` reuse. We allocate one chain per document. This causes marginally more allocations than Java but preserves the important per-token allocation pattern.

### License and attribution

Lucene is Apache-2.0, compatible. Each transliterated C source file carries the upstream license header and a note identifying the original Lucene 9.7.0 file.

## Architecture

### TokenStream as vtable struct

```c
typedef struct TokenStream {
    bool (*increment_token)(struct TokenStream *);
    void (*reset)(struct TokenStream *);
    void (*end)(struct TokenStream *);
    void (*close)(struct TokenStream *);
    CharTermAttribute *term_attr;
    OffsetAttribute   *offset_attr;
    TypeAttribute     *type_attr;
    PosIncAttribute   *posinc_attr;
} TokenStream;
```

`StandardTokenizer` and `LowerCaseFilter` each embed a `TokenStream` as their first field. Filter and tokenizer **share the same attribute instances by pointer**, which is how Java's `AttributeSource` works at runtime and is what makes `LowerCaseFilter` able to modify "the token" without allocating.

### UTF-16 inside the scanner

JFlex's character-class tables are indexed by Java `char` (UTF-16 code units). Retargeting them to UTF-32 would mean regenerating the tables, which violates "transliterate the generated file." Therefore:

- UTF-8 input is converted once per document to UTF-16 on entry to `std_tokenizer::reset`.
- The scanner's `zzBuffer` is `uint16_t *`.
- `CharTermAttribute::buffer` is `uint16_t *`. A `char_term_attr_get_utf8` helper converts on demand when a consumer wants bytes.
- Offsets emitted by the scanner are UTF-16 code-unit offsets into the original text, matching Lucene.

### Attribute allocation

```c
typedef struct CharTermAttribute {
    uint16_t *buffer;
    int32_t   length;
    int32_t   capacity;
} CharTermAttribute;
```

`char_term_attr_resize_buffer` mirrors `ArrayUtil.oversize()` — same growth factor (~1.125x + 8). One allocation at init, occasional growth, zero per-token churn.

### Analyzer chain

`std_analyzer_token_stream(analyzer, utf8_text)` builds a fresh `StandardTokenizer` + `LowerCaseFilter`, wires them, returns the top (filter). One chain per document; no thread-local reuse.

### Indexer integration

```c
TokenStream *ts = std_analyzer_token_stream(analyzer, body);
ts->reset(ts);
while (ts->increment_token(ts)) {
    /* Read ts->term_attr->buffer (uint16_t), ts->term_attr->length
       → convert to UTF-8 → hash into inverted index */
}
ts->end(ts);
ts->close(ts);
```

No `TokenList`, no `strdup`-per-token. The indexer allocates once per *unique* term when it goes into the hash, matching Java's `BytesRefHash` copy-on-add.

### Allocation budget

| Scope | Count per document | Notes |
|---|---|---|
| Chain build | ~7 small structs | analyzer chain + 4 attributes |
| `zzBuffer` | 1 × 4096 UTF-16 (8 KB) | may grow once on large docs |
| `term_attr.buffer` | 1 × 10 UTF-16 init | grows a few times per doc |
| Per token | 0 | scanner mutates in place |
| Per unique term | 1 allocation (in `index.c`) | matches Java |

## Verification

### What we compare

Per token: `(term_utf8, start_offset, end_offset, type, position_increment)`. Offsets are UTF-16 code-unit offsets into the original text. Type is the Lucene string (`"<ALPHANUM>"`, `"<NUM>"`, `"<IDEOGRAPHIC>"`, etc.), not our integer.

### Dumpers

- **`LuceneTokenStreamDumper.java`** — new. Uses `StandardAnalyzer.tokenStream("contents", reader)`, pumps `incrementToken()`, writes one line per token to TSV: `doc_id \t term \t start \t end \t type \t posinc`.
- **`test_tokenstream_dump_main.c`** — new. Same interface, same TSV format, uses the new `std_analyzer_token_stream` path.
- **`test_tokenstream_equivalence.py`** — new. Runs both dumpers on the same input, diffs. Must be byte-identical. On divergence, prints the first 20 mismatched lines with context.

### Corpora

1. **Unit corpus** — hand-crafted UTF-8, ~200 lines. Covers scanner edges: ASCII alphanum, `1.5` and `3,14`, `don't`, Hebrew WB7a, hyphen splits, `foo_bar` (ExtendNumLet), Thai runs, single Han, Hiragana, Katakana sequences, Hangul, Hangul+ALetter promotion, emoji (Extended_Pictographic), keycap bases (must NOT tokenize), surrogate-pair CJK, combining marks, `MAX_TOKEN_LENGTH=255` cutoff.
2. **Integration corpus** — DaCapo `wikipedia-linedoc-small.dat`, 500 articles.
3. **Full validation corpus** — DaCapo default line-doc. Manual, not in CI.

### Test tiers

| Tier | When | Input | Target |
|---|---|---|---|
| `make test` | every commit | unit corpus | zero diff |
| `make test-equivalence` | every commit | DaCapo small | zero diff |
| manual | milestone | DaCapo default/large | zero diff |

Any non-zero diff on tier 1 or 2 blocks merge. No partial-match loophole.

### Incremental verification

The scanner is ~4000 lines. Port and diff in pieces:

1. Scanner tables + `getNextToken()` returning type codes only → diff `(type, start, end)` only.
2. Add term-text extraction → diff `(term, start, end, type)`.
3. Add `LowerCaseFilter` → diff lowercased term.
4. Add position increment → diff all 5 fields.

Each diff must be clean before the next starts.

## Milestones

**M1 — TokenStream + attribute scaffolding** (~1 day).
Port `TokenStream` vtable, `CharTermAttributeImpl`, `OffsetAttributeImpl`, `TypeAttributeImpl`, `PositionIncrementAttributeImpl`. Unit tests: attribute buffer grow matches `ArrayUtil.oversize()`, resize semantics, `copyBuffer`/`append`/`setLength`, UTF-8 round-trip. Stub `TokenStream` emits two hardcoded tokens to exercise dispatch.
Exit: unit tests green.

**M2 — JFlex tables + `zzRefill` + scanner skeleton** (~2 days, highest risk).
Copy `zzCMap`, `zzTrans`, `zzAttribute`, `zzAction` as C byte arrays. Transliterate the unpack routines. Allocate `zzBuffer`. Implement `zzRefill` (consumes pre-converted UTF-16). Scanner state fields, `yyreset()`, UTF-8→UTF-16 conversion. `getNextToken()` returning only type code + offsets.
Exit: **diff test 1 passes** — `(start, end, type)` identical to Java on unit corpus.

**M3 — Term text extraction** (~0.5 day).
`StandardTokenizer::incrementToken()` copies `zzBuffer[zzStartRead..zzMarkedPos]` into `term_attr` via `CharTermAttribute::copyBuffer`. `MAX_TOKEN_LENGTH=255` truncation matches Java.
Exit: **diff test 2 passes** — `(term, start, end, type)` identical on unit corpus + DaCapo small.

**M4 — `LowerCaseFilter`** (~0.5 day).
Port `LowerCaseFilter.java`. Lowercases via `u_tolower` (ICU), handling UTF-16 surrogate pairs. If the diff finds divergence on specific codepoints vs Java's `Character.toLowerCase`, fall back to embedded Unicode tables. Tracked as a watch-item in the plan.
Exit: **diff test 3 passes** — lowercased term matches.

**M5 — `StandardAnalyzer` + chain construction** (~0.5 day).
Port `StandardAnalyzer.java` + `TokenStreamComponents` wiring. No thread-local reuse.
Exit: **diff test 4 passes** — full 5-field TSV identical on unit corpus + DaCapo small.

**M6 — `c-luindex` integration** (~1 day).
Rewire `index.c::index_add_document` to consume `TokenStream` incrementally. Delete `tokenizer.c`. Update `luindex.c`, replace `test_tokenizer_main.c` with new tests, update `test_luindex_equivalence.py` expected allocation stats. Update fidelity scorecard entry: mechanism changes from "ICU UAX#29 tokenizer" to "JFlex-transliterated StandardTokenizer (byte-identical to Lucene 9.7.0)".
Exit: `make test` green; `make test-equivalence` still green; term match stays 100%.

**M7 — Full-sweep validation** (~0.5 day).
Run diff on DaCapo default line-doc (manual, not in CI). Run `perf_harness/run_harness.py --benchmarks luindex --size small,default --trials 5` on the Linux measurement host. Record new allocation profile + timing.
Exit: zero diff on default corpus. Updated numbers in `VALIDATION.md` (full rewrite) and `docs/benchmark-fidelity-scorecard.md`.

**Total:** ~6 engineering days. M2 gates everything; if it doesn't match, stop and fix before M3.

## Stale-doc cleanup (part of the plan)

- `c-luindex/VALIDATION.md` — rewrite from scratch. Current text describes an ASCII-only tokenizer that no longer exists.
- `docs/benchmark-fidelity-scorecard.md` — update luindex row.
- `C_BENCHMARKS.md` — update luindex description.

## Risks and open items

- **M2 table transcription.** Largest risk. Mitigation: copy the packed-string encoding verbatim and transliterate the unpack routine from Java; do not hand-convert tables.
- **`u_tolower` vs `Character.toLowerCase` divergence.** ICU and the JDK can source Unicode data from different versions. If the diff finds a divergent codepoint, fall back to transliterating the JDK's lowercase table.
- **Surrogate-pair handling in the scanner.** The JFlex-generated code has explicit surrogate handling for supplementary codepoints (CJK). Port verbatim; do not reinterpret.
- **Offset semantics.** Java offsets are UTF-16 code units. This is what Java Lucene consumers see. Emit them unchanged; do not convert to UTF-8 byte offsets inside the tokenizer.
- **Allocation-profile regression test.** After M6, `c-luindex/--alloc-stats` numbers will change substantially (fewer strdups, different size distribution). Update the baseline in `test_luindex_equivalence.py` rather than expecting old numbers.
