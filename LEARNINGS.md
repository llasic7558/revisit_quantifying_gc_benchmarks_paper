# Benchmarks — Learnings & History

This document captures non-obvious lessons learned building the C benchmark implementations.

## Project Overview

C re-implementations of DaCapo Java benchmarks for the Hertz & Berger (OOPSLA 2005) replication study. Five benchmarks: c-luindex, c-lusearch, c-sunflow, c-xalan, c-h2. Each serves as a ground-truth explicit memory management baseline.

## Critical Discovery: DaCapo Benchmarks Are Thin Wrappers (Apr 2026)

DaCapo's benchmark source files contain almost no algorithmic code. They are thin wrappers around upstream libraries:

| Benchmark | DaCapo Source | Actual Algorithms |
|-----------|--------------|-------------------|
| lusearch | 1 file: `Search.java` (calls `IndexSearcher.search()`) | Apache Lucene 9.10.0 |
| luindex | 1 file: `Index.java` (calls `IndexWriter.addDocument()`) | Apache Lucene 9.10.0 |
| sunflow | Zero DaCapo source | Sunflow 0.07.2 (downloaded from SourceForge) |
| xalan | 1 file: `XSLTBench.java` (calls `Transformer.transform()`) | Apache Xalan-J 2.7.2 |

To verify C implementations, you must study the upstream library source code (Lucene, Sunflow, Xalan-J), not the DaCapo wrappers.

## Lucene Exact-Match Rebuild (Apr 2026)

### Three Critical Bugs in Original C Implementation

1. **Wrong stop words**: C used 33 English stop words; Lucene's `StandardAnalyzer()` (no-arg constructor in Lucene 9.x) uses **zero stop words**. The 33 stop words come from `EnglishAnalyzer`, a different class entirely.

2. **Wrong tokenizer**: C used simple `isalpha()` character runs. Lucene uses UAX#29 Unicode word segmentation via a JFlex-generated scanner. Differences: apostrophes kept within words (`don't` → 1 token), numbers kept (`3.14`), hyphens split, CJK handled per-character.

3. **Wrong BM25 normalization**: C used exact float document lengths. Lucene compresses document field lengths to a single byte via `SmallFloat.intToByte4()`, then uses a 256-entry LENGTH_TABLE at scoring time.

These bugs caused 25% of queries to return wrong results (508/2044 terms with Java hits but C misses).

### SmallFloat Encoding — The Algorithm That Wasn't What We Thought

Lucene's `SmallFloat.intToByte4()` uses a float-like encoding with **4 significant bits** (3 explicit mantissa + 1 implicit leading bit), NOT 4 explicit mantissa bits as initially assumed.

**Wrong implementation** (4 explicit mantissa bits, NUM_FREE=24):
```
encode(100) = 81, encode(16353) = 199
```

**Correct implementation** (3+1 mantissa bits, NUM_FREE=24):
```
encode(100) = 57, encode(16353) = 119
```

The core algorithm:
```c
// longToInt4: subnormal (0-7) stored directly
// Normal: ((shift+1) << 3) | (3 explicit mantissa bits)
// Implicit leading 1 is stripped on encode, restored on decode
```

Getting this wrong caused ALL 500 document norms to be wrong (only 1.2% matched), which cascaded into mean score differences of 0.14 and 17.5% rank/doc mismatches.

**Lesson**: When porting encoding algorithms, verify against the actual library output for specific values. Don't trust descriptions — run `SmallFloat.intToByte4(100)` and compare.

### Lucene's BM25 Formula — Rewritten for Float Monotonicity

Lucene doesn't use the textbook BM25 formula. It uses a mathematically equivalent rewrite that guarantees monotonicity in single-precision float arithmetic:

```c
// Textbook (what we had):
score = idf * (tf * (k1 + 1)) / (tf + k1 * (1 - b + b * dl/avgdl))

// Lucene (what we need):
normInverse = 1 / (k1 * (1 - b + b * dl/avgdl))
score = weight - weight / (1 + tf * normInverse)
```

The 256-entry `normInverse` cache is precomputed once per search (indexed by norm byte), not per document.

### avgdl Uses Exact sumTotalTermFreq, Not Decoded Norms

Lucene computes `avgdl = (float)((double)sumTotalTermFreq / (double)docCount)` using the exact sum of all term frequencies, NOT the lossy decoded norms. The norms are only used for per-document length in the BM25 formula.

### ICU4C vs Lucene StandardTokenizer — Close But Not Identical

ICU's `UBRK_WORD` iterator and Lucene's JFlex-based `StandardTokenizer` implement UAX#29 differently for edge cases:

- Korean date suffixes: `"1일"` — ICU keeps as one token, Lucene may split
- Greek compound words: different boundary rules
- Emoji characters: Lucene has specific Extended_Pictographic handling

**Solution**: Don't use `UBRK_WORD`. Instead, use ICU only for Unicode property lookups (`u_getIntPropertyValue`, `u_hasBinaryProperty`, `u_tolower`) and implement the JFlex grammar rules as a hand-written scanner. This gives byte-identical tokenization.

### Tie-Breaking in Top-N Collection

Lucene's `HitQueue.lessThan()` breaks score ties by document ID (lower doc_id wins). Without this, 17% of rankings differ even with correct scores.

```c
// Min-heap comparator matching Lucene:
if (a->score != b->score) return a->score < b->score;
return a->doc_id > b->doc_id;  // higher doc_id is "less" (worse)
```

### Final Validation Results

After all fixes, comparing C against Java Lucene 9.7 on DaCapo small (500 docs, 98K+ terms, 2560 queries):

| Metric | Result |
|--------|--------|
| Common terms | 98,905 / 98,912 (99.99%) |
| Term freq match | 100% on all common terms |
| Per-doc norms | 500/500 (100%) identical |
| Search rank+doc | 2,457/2,457 (100%) identical |
| Score difference | max 2.2e-5 (float rounding) |

## Benchmark Design Principles

### What C Benchmarks Are For

The C benchmarks serve as **ground-truth explicit memory management baselines**. They implement the same algorithms as the Java versions but use native `malloc`/`free`. The comparison reveals the true cost of garbage collection.

### Key Difference: Stack vs Heap Allocation

In C, small temporary values (Vec3, Ray in sunflow) are stack-allocated. In Java, every `new Vec3()` is a heap allocation creating GC pressure. This is the **fundamental difference** the study measures — not algorithmic differences, but memory management overhead.

### Validation Approach

Each benchmark has:
1. **Unit tests** (`test_*_main.c`) — verify individual module correctness
2. **Java golden references** (`Lucene*.java`, `JavaSunflow.java`, etc.) — run the real Java library, export results in comparable format
3. **Term/result comparison** — diff C output against Java golden for exact match

## Build Notes

- ICU4C required for c-luindex and c-lusearch (UAX#29 tokenization, Unicode lowercasing)
- Install: `brew install icu4c` (macOS) or `apt install libicu-dev` (Linux)
- ICU is keg-only on macOS, Makefile auto-detects via `brew --prefix icu4c`
- Lucene 9.7.0-SNAPSHOT JARs in `lib/` dirs are for validation only, not required at C runtime
