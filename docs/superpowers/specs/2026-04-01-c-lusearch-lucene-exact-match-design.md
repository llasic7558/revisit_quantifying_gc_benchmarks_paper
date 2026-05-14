# c-lusearch + c-luindex: Exact Lucene 9.10.0 Behavioral Match

## Purpose

Rebuild c-luindex and c-lusearch to produce identical results to Apache Lucene 9.10.0 as used by DaCapo Chopin's lusearch benchmark. The current implementations have three critical bugs:
1. **Wrong stop words**: C uses 33 English stop words; Lucene's `StandardAnalyzer` uses **none**
2. **Wrong tokenizer**: C uses `isalpha()` character runs; Lucene uses **UAX#29 Unicode word segmentation**
3. **Wrong BM25 normalization**: C uses exact float doc lengths; Lucene compresses to a **single byte via SmallFloat**

These bugs cause 25% of queries to return wrong results (508/2044 terms with Java hits but C misses).

## What DaCapo Chopin Actually Uses

Both `luindex` and `lusearch` use `new StandardAnalyzer()` (no-arg constructor):
- `StandardTokenizer` (JFlex UAX#29) + `LowerCaseFilter` + `StopFilter(EMPTY_SET)`
- No stop words, no stemming, no possessive filter
- Max token length: 255
- Scoring: default `BM25Similarity` (k1=1.2, b=0.75)
- Query files: single terms, one per line (256 terms/file) — no boolean operators

## Architecture

```
DaCapo linedoc files (Wikipedia articles)
         |
         v
+---------------------------------------------+
| c-luindex                                   |
|  input.c      - parse linedoc format        |
|  tokenizer.c  - ICU4C UAX#29 + lowercase    |
|                  (no stop words)             |
|  index.c      - inverted index (hash table) |
|  norms.c      - SmallFloat byte encoding    |
|  writer.c     - index.bin + norms.bin       |
+---------------------+-----------------------+
                      |  index.bin (terms + postings)
                      |  norms.bin (1 byte per doc)
                      v
+---------------------------------------------+
| c-lusearch                                  |
|  index_reader.c - load index + norms        |
|  searcher.c     - BM25 (Lucene formula,     |
|                    LENGTH_TABLE decoding)    |
|  query.c        - load + lowercase queries  |
|  lusearch.c     - threading + output        |
+---------------------+-----------------------+
                      |  lusearch.out0, out1, ...
                      v
+---------------------------------------------+
| Validation                                  |
|  LuceneTermDumper.java - index term parity  |
|  LuceneSearcher.java   - search result      |
|                           parity             |
+---------------------------------------------+
```

## Tokenizer: ICU4C UAX#29

Replace `isalpha()` splitting with ICU4C's break iterator to match Lucene's `StandardTokenizer`.

```c
#include <unicode/ubrk.h>
#include <unicode/ustring.h>
#include <unicode/uchar.h>

// 1. Convert input UTF-8 -> UTF-16 (ICU works in UTF-16)
// 2. Create word break iterator: ubrk_open(UBRK_WORD, "en_US", ...)
// 3. Iterate word boundaries:
//    - ubrk_getRuleStatus() in UBRK_WORD_LETTER (200-299) -> keep
//    - ubrk_getRuleStatus() in UBRK_WORD_NUMBER (100-199) -> keep
//    - UBRK_WORD_NONE (0-99) -> skip (whitespace/punctuation)
// 4. Convert each kept token UTF-16 -> UTF-8
// 5. Lowercase via u_strToLower() (Unicode-aware)
// 6. Enforce max token length 255 bytes
// 7. No stop words, no stemming
```

What this handles correctly that `isalpha()` doesn't:
- `"don't"` -> `"don't"` (one token, apostrophe kept)
- `"3.14"` -> `"3.14"` (numeric token, kept)
- `"foo-bar"` -> `"foo"`, `"bar"` (hyphen splits)
- Unicode letters (accented chars) properly recognized

## Norm Encoding: SmallFloat

Lucene compresses document field lengths to a single byte via `SmallFloat.intToByte4()`.

### Encoding (c-luindex, at index time)

```c
// Values 0-23: stored exactly (NUM_FREE_VALUES = 24)
// Values 24+: 4-bit mantissa float encoding
// Clamp to 255 for very large doc lengths
uint8_t encode_norm(int32_t doc_length) {
    if (doc_length < 24) return (uint8_t)doc_length;
    int shift = 0;
    int adjusted = doc_length - 24;
    while (adjusted >= 16) {
        adjusted >>= 1;
        shift++;
    }
    int encoded = 24 + shift * 16 + adjusted;
    return (uint8_t)(encoded < 255 ? encoded : 255);
}
```

### Decoding (c-lusearch, at search time)

```c
// 256-entry static table mapping encoded byte -> decoded doc length
static float LENGTH_TABLE[256];

void init_length_table(void) {
    for (int i = 0; i < 256; i++) {
        LENGTH_TABLE[i] = (float)decode_norm(i);
    }
}
```

### Norms file format (`norms.bin`)

```
[4 bytes] num_docs (uint32, for validation)
[num_docs bytes] norm bytes (one uint8 per doc, in doc_id order)
```

Separate file from `index.bin` to keep the index format clean and mirror Lucene's own design (norms in `.nvd`/`.nvm` files).

## BM25 Scoring: Lucene's Exact Formula

### Precomputed cache (once per search term)

```c
float idf = logf(1.0f + ((float)num_docs - (float)df + 0.5f) / ((float)df + 0.5f));
float weight = idf;  // boost = 1.0 for term queries

// avgdl uses EXACT sumTotalTermFreq (not decoded norms)
// Computed at index load by summing all term_freq values from posting lists
// This matches Lucene: avgdl = (float)((double)sumTotalTermFreq / (double)docCount)
float avgdl = (float)((double)sum_total_term_freq / (double)num_docs);

// 256-entry cache indexed by norm byte
// Per-doc dl uses DECODED norms (lossy), but avgdl is exact
float cache[256];
for (int i = 0; i < 256; i++) {
    cache[i] = 1.0f / (K1 * ((1.0f - B) + B * LENGTH_TABLE[i] / avgdl));
}
```

### Per-document scoring

```c
// Lucene's rewritten formula (guarantees float monotonicity)
float normInverse = cache[norms[doc_id]];
float score = weight - weight / (1.0f + (float)tf * normInverse);
```

This is mathematically equivalent to the textbook `idf * tf / (tf + k1 * (1-b+b*dl/avgdl))` but avoids float precision issues.

### Constants

- `K1 = 1.2f`
- `B = 0.75f`
- `boost = 1.0f` (always, for single term queries)

## Query Handling

- Read query files: one term per line, 256 terms per file
- Lowercase each term using ICU `u_strToLower()` before index lookup
- Binary search in sorted term array
- Term not found -> 0 results (no error)

## Index Format

`index.bin` unchanged:

```
[4B] num_terms (uint32)
[4B] num_docs (uint32)
For each term (sorted lexicographically):
  [2B] term_length (uint16)
  [term_length B] term string (UTF-8, no null terminator)
  [4B] posting_count (uint32)
  For each posting:
    [4B] doc_id (uint32)
    [4B] term_freq (uint32)
```

`norms.bin` added:

```
[4B] num_docs (uint32)
[num_docs B] encoded norm bytes
```

## Output Format

Per-thread output files (`lusearch.outN`):

```
<term>\t<num_hits>
  <rank>\t<doc_id>\t<score>
```

Scores formatted with `%.6f`. Ranks 1-indexed, sorted by score descending.

## Validation

### Layer 1: Term-list parity (c-luindex vs Lucene)

`LuceneTermDumper.java` indexes the same linedoc file with `new StandardAnalyzer()`, dumps all terms with `doc_count` and `total_freq` to TSV. c-luindex produces the same format. **Zero differences required.**

### Layer 2: Search result parity (c-lusearch vs Lucene)

`LuceneSearcher.java` searches with default BM25, exports `(term, rank, doc_id, score)` TSV. c-lusearch produces same format. **Exact match on `(term, rank, doc_id)`, score within 1e-6.** Run on DaCapo `small` preset (10 query sets, 2,560 term lookups).

### Layer 3: Unit tests

- `test_tokenizer`: verify ICU tokenizer output matches Lucene's StandardTokenizer
  - `"don't"` -> `["don't"]`
  - `"3.14"` -> `["3.14"]`
  - `"foo-bar"` -> `["foo", "bar"]`
  - `"Hello World"` -> `["hello", "world"]`
- `test_norms`: verify `encode_norm()` / `decode_norm()` match Lucene's SmallFloat for values 0-255 and key doc lengths (1, 23, 24, 25, 100, 1000, 100000)
- `test_bm25`: verify scores match Lucene's rewritten formula for known inputs
- `test_index_reader`: load minimal index + norms, verify round-trip
- `test_searcher`: end-to-end single-term search, verify score matches hand-computed Lucene formula

### Success criteria

Layer 1 and Layer 2 produce zero differences on DaCapo `small` size.

## Dependencies & Build

### ICU4C

```makefile
# macOS (Homebrew): brew install icu4c
ICU_PREFIX := $(shell brew --prefix icu4c 2>/dev/null)
ICU_CFLAGS := -I$(ICU_PREFIX)/include
ICU_LDFLAGS := -L$(ICU_PREFIX)/lib -licuuc -licudata -licui18n

# Linux / Docker: apt install libicu-dev
ICU_CFLAGS := $(shell pkg-config --cflags icu-uc icu-i18n)
ICU_LDFLAGS := $(shell pkg-config --libs icu-uc icu-i18n)
```

Docker: add `libicu-dev` to builder stage `apt-get install`.

### File Changes

| File | Action |
|------|--------|
| `c-luindex/tokenizer.c` | Rewrite: ICU4C UAX#29, no stop words |
| `c-luindex/luindex.h` | Update: remove stop word table, add norm types |
| `c-luindex/norms.c` | New: SmallFloat encode/decode, LENGTH_TABLE |
| `c-luindex/writer.c` | Update: write norms.bin alongside index.bin |
| `c-luindex/Makefile` | Update: ICU flags |
| `c-lusearch/index_reader.c` | Update: load norms.bin, compute sumTotalTermFreq from postings |
| `c-lusearch/searcher.c` | Update: Lucene BM25 formula, LENGTH_TABLE scoring |
| `c-lusearch/query.c` | Update: ICU lowercase on query terms |
| `c-lusearch/lusearch.h` | Update: add norms + sumTotalTermFreq to SearchIndex |
| `c-lusearch/Makefile` | Update: ICU flags |
| `c-lusearch/LuceneSearcher.java` | Update: verify StandardAnalyzer defaults |
| `c-luindex/LuceneTermDumper.java` | Update: verify StandardAnalyzer defaults |
| Unit tests | Update: new tokenizer tests, norm tests, updated BM25 tests |
| `install_deps.sh` | Update: add --icu flag |
