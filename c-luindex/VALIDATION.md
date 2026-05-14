# C luindex Validation Results

## Overview

C re-implementation of DaCapo's luindex benchmark (text indexing of Wikipedia articles) for the Hertz & Berger (OOPSLA 2005) replication. The tokenization layer is a line-for-line transliteration of Lucene 9.7.0's `StandardAnalyzer` stack, so output is byte-identical to Java Lucene by construction. See `docs/superpowers/specs/2026-04-22-c-luindex-lucene-transliteration-design.md` for the transliteration scope.

## Fidelity

### Byte-identical token output

`make test-tokenstream-equivalence` dumps the token stream of both the C tokenizer and Java `StandardAnalyzer` over the same input and diffs the result. Three tiers are compared:

- `tso` — `(doc_id, type, start, end)` — exercises the scanner only.
- `tsmf` — adds term text and exercises `CharTermAttribute`.
- `all` — adds position increment; full `StandardAnalyzer` output.

Zero diff on all three tiers across three corpora:

| Corpus | Lines | Tier `tso` | Tier `tsmf` | Tier `all` |
|---|---|---|---|---|
| Hand-crafted unit (`data/tokenizer_unit_corpus.txt`) | 15 | ✔ | ✔ | ✔ |
| DaCapo small (`data/enwiki-anarchism-abydos.md`) | 500 | ✔ | ✔ | ✔ |
| DaCapo default second file (`data/enwiki-abydos-copleston.md`) | 5500 | — | — | ✔ |

### Term-dump agreement

Indexing the DaCapo small corpus (`enwiki-anarchism-abydos.md`, 500 articles) and comparing the resulting inverted index terms to Java Lucene's `StandardAnalyzer` output (see `LuceneTermDumper.java`):

| Metric | C luindex | Java Lucene 9.7.0 |
|---|---|---|
| Total unique terms | 98,912 | 98,912 |
| Pure-alpha terms | identical set | identical set |
| Pure-alpha overlap | **100.0%** | **100.0%** |
| doc_count agreement | **100.0%** | — |
| total_freq agreement | **100.0%** | — |

The equivalence test (`test_luindex_equivalence.py`) asserts all three agreement metrics at `1.0` exact.

## How to reproduce

### Local token-stream diff

```bash
cd benchmarks/c-luindex
make setup-data                # copies DaCapo luindex inputs into data/
make test-tokenstream-equivalence
```

Expected output:
```
EQUIVALENCE OK — tso:  data/tokenizer_unit_corpus.txt
EQUIVALENCE OK — tsmf: data/tokenizer_unit_corpus.txt
EQUIVALENCE OK — all:  data/tokenizer_unit_corpus.txt
EQUIVALENCE OK — tso:  data/enwiki-anarchism-abydos.md
EQUIVALENCE OK — tsmf: data/enwiki-anarchism-abydos.md
EQUIVALENCE OK — all:  data/enwiki-anarchism-abydos.md
```

### Term-dump equivalence

```bash
cd benchmarks
python3 -m pytest c-luindex/test_luindex_equivalence.py -v
```

Seven tests, all asserting 100% agreement.

### End-to-end indexing

```bash
cd benchmarks/c-luindex
./luindex -s small --alloc-stats --dump-terms /tmp/c_terms.tsv
java -cp ".:lib/*" LuceneTermDumper data/enwiki-anarchism-abydos.md /tmp/j_terms.tsv
diff -q <(cut -f1 /tmp/c_terms.tsv | sort) <(cut -f1 /tmp/j_terms.tsv | sort)
```

Pure-alpha terms on both sides match exactly.

## Allocation profile

`./luindex -s small --alloc-stats`:

```
Documents:    500
Unique terms: 98,912
Total time:   ~0.8 s

malloc calls: 412,512
free calls:   402,650
total bytes:  48.67 MB

Size distribution:
    0-16 bytes:   93,826
   17-32 bytes:  206,924
   33-64 bytes:      925
   65-128 bytes: 100,562
  129-256 bytes:   4,752
  257-512 bytes:   3,017
  513-1024 bytes:  1,087
  1025+ bytes:    1,419
```

`./luindex -s default --alloc-stats`:

```
Documents:    6,000
Unique terms: 505,455
Total time:   ~10 s

malloc calls: 2,181,980
total bytes:  436.31 MB
```

Per-document allocation dominated by per-unique-term hash-entry insertion (matching Java Lucene's `BytesRefHash` copy-on-add). Per-token tokenization work happens in a reused `CharTermAttribute` buffer — zero per-token heap churn. This is the allocation shape the transliteration was designed to produce (spec §Architecture).

## Design notes

The transliterated stack is not a clean-slate reimplementation. Every file is traceable to an upstream Lucene 9.7.0 source file:

| C file | Java source |
|---|---|
| `std_tokenizer_impl.{h,c}` + `std_tokenizer_impl_tables.h` | `lucene/core/.../standard/StandardTokenizerImpl.java` |
| `std_tokenizer.{h,c}` | `lucene/core/.../standard/StandardTokenizer.java` |
| `lowercase_filter.{h,c}` | `lucene/core/.../analysis/LowerCaseFilter.java` |
| `char_term_attr.{h,c}` | `lucene/core/.../tokenattributes/CharTermAttributeImpl.java` |
| `offset_attr.{h,c}` | `lucene/core/.../tokenattributes/OffsetAttributeImpl.java` |
| `type_attr.{h,c}` | `lucene/core/.../tokenattributes/TypeAttributeImpl.java` |
| `posinc_attr.{h,c}` | `lucene/core/.../tokenattributes/PositionIncrementAttributeImpl.java` |
| `std_analyzer.{h,c}` | `lucene/core/.../standard/StandardAnalyzer.java` |
| `token_stream.{h,c}` | simplified `AttributeSource` + `TokenStream` abstract class pair |
| `lucene_chars.{h,c}` | UTF-8 ↔ UTF-16 support (`java.lang.String` encoding) |

Packed JFlex tables are extracted mechanically by `tools/extract_jflex_tables.py` so the transliteration stays reproducible if we ever re-pin to a different Lucene version.

## Tests

```bash
cd benchmarks/c-luindex && make test
```

Seven test drivers, all passing:
- `test_input_main` — line-doc parser
- `test_index_main` — inverted index via `StandardAnalyzer`
- `test_writer_main` — binary index writer via `StandardAnalyzer`
- `test_norms_main` — 1,012 `SmallFloat` encode/decode cases
- `test_lucene_chars_main` — UTF conversion round-trips
- `test_char_term_attr_main` — growable term buffer (`ArrayUtil.oversize`)
- `test_token_stream_main` — vtable dispatch + attribute sharing

Plus the two equivalence suites (`test_tokenstream_equivalence.py`, `test_luindex_equivalence.py`) described above.
## Allocation Pressure (vs Java DaCapo, default size)

Captured via JFR with `-XX:-UseTLAB` on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.
Raw data: `perf_harness/results_alloc_fidelity/luindex_default.jfr` (gitignored).

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocation count | 2.2M | 8.1M | 3.72× |
| Allocated bytes | 436.31 MB | 340.43 MB | 0.78× |
| Peak RSS / heap | 163.71 MB | 184.00 MB | 1.12× |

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
