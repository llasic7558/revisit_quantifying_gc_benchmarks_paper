# Benchmark Equivalence Test Suites

**Date**: 2026-03-26
**Status**: Approved

## Purpose

Create per-benchmark pytest test suites that validate C benchmark outputs against Java DaCapo reference outputs. Each benchmark gets its own independent test suite with a Java reference tool that generates comparable outputs, golden files for offline testing, and `test_outputs/` artifacts for visual inspection.

## Scope

Four test suites, one per C benchmark:
- `c-luindex/test_equivalence.py`
- `c-lusearch/test_equivalence.py`
- `c-sunflow/test_equivalence.py`
- `c-xalan/test_equivalence.py`

Plus shared infrastructure in `benchmarks/conftest.py`.

## Architecture

### Directory Structure

```
benchmarks/
  conftest.py                         # shared fixtures, comparison utilities, pytest flags
  c-luindex/
    LuceneTermDumper.java             # (already exists)
    test_equivalence.py
    golden/                           # gitignored, generated with --regenerate
      terms.tsv
      metadata.json
    test_outputs/                     # populated every test run
      c_terms.tsv
      diff_terms.tsv
      comparison_report.txt

  c-lusearch/
    LuceneSearcher.java               # NEW
    test_equivalence.py
    golden/
      search_results.tsv
      metadata.json
    test_outputs/
      c_search_results.tsv
      diff_search.tsv
      comparison_report.txt

  c-sunflow/
    # No Java reference tool — C-as-golden approach (see sunflow section)
    test_equivalence.py
    golden/
      render_32x32.ppm                # C-as-golden after manual inspection
      render_checksum.json
      metadata.json
    test_outputs/
      c_render_32x32.ppm
      diff_32x32.ppm
      comparison_report.txt

  c-xalan/
    XalanTransformer.java              # NEW
    test_equivalence.py
    golden/
      transform_outputs/
        *.html                         # one per XML input file
      metadata.json
    test_outputs/
      c_transform_*.html
      diff_*.txt
      comparison_report.txt
```

### Golden File Policy

- **Not committed to git** — generated on demand with `--regenerate`.
- Each `golden/metadata.json` stores: input file SHA256, Java version, generation timestamp.
- If golden files are missing, tests skip with a clear message rather than failing.
- `golden/` and `test_outputs/` directories added to `.gitignore`.

## Shared Infrastructure: `conftest.py`

### Custom Pytest Flags

| Flag | Description |
|------|-------------|
| `--regenerate` | Re-run Java reference tools to refresh golden files |
| `--full` | Run full query set for lusearch (default: first 10 query files) |
| `--no-save-outputs` | Skip writing to `test_outputs/` (default: save enabled) |

### Shared Fixtures

```python
dacapo_jar()                              # resolves dacapo-23.11-MR2-chopin.jar path
dacapo_data()                             # resolves extracted DaCapo data directory
java_home()                               # resolves Java for running reference tools
```

### Java Helpers

```python
compile_java(src, classpath, outdir)      # javac wrapper
run_java(classpath, main, args)           # java wrapper, returns stdout
```

### Comparison Utilities

```python
load_tsv(path)                            # parse TSV → list of dicts
compare_terms(c_terms, java_terms)        # term overlap, doc_count/freq agreement
compare_rankings(c_results, java_results) # top-K overlap, rank correlation
compare_images(c_ppm, ref_ppm, tolerance) # pixel diff, PSNR calculation
compare_html(c_html, java_html)           # structural comparison, text overlap
normalize_html(text)                      # strip whitespace, normalize attributes
```

### Output Saving

```python
save_test_output(benchmark_dir, name, content)  # writes to test_outputs/
save_diff_report(benchmark_dir, name, report)    # comparison summary
```

## Test Suite 1: c-luindex

**Java reference tool**: `LuceneTermDumper.java` (already exists)

Indexes the same DaCapo linedoc input with Lucene's StandardAnalyzer, dumps all terms with `doc_count` and `total_freq` as TSV.

**Golden file**: `golden/terms.tsv` — header `term\tdoc_count\ttotal_freq`, one row per term.

### Tests

| Test | What it checks | Threshold |
|------|---------------|-----------|
| `test_document_count` | C indexes same number of documents as input lines | Exact match |
| `test_term_overlap` | Pure-alpha term vocabulary overlap | >= 99% |
| `test_doc_count_agreement` | For shared terms, doc_count matches | >= 90% of joined terms |
| `test_total_freq_agreement` | For shared terms, total_freq matches | >= 85% of joined terms |
| `test_c_only_terms_explained` | C-only terms come from ASCII splitting of Unicode tokens | Informational (no fail) |
| `test_java_only_terms_explained` | Java-only terms are stop words or single chars | Informational (no fail) |

### Test Outputs

- `test_outputs/c_terms.tsv` — full C term dump
- `test_outputs/diff_terms.tsv` — side-by-side: `term, c_doc_count, java_doc_count, c_freq, java_freq, match`
- `test_outputs/comparison_report.txt` — summary metrics

### Flow

1. Load `golden/terms.tsv` (or skip if missing and `--regenerate` not set)
2. Run `./luindex --linedoc <input> --dump-terms <tmp>` to get C terms
3. Parse both TSVs, filter to pure-alpha terms
4. Compare and save outputs

## Test Suite 2: c-lusearch

**Java reference tool**: `LuceneSearcher.java` (NEW)

Builds a Lucene index from the same linedoc input (reusing `LuceneTermDumper`'s indexing logic), loads DaCapo query files, runs BM25-scored `TermQuery` per query term with Lucene's defaults (k1=1.2, b=0.75), outputs top-10 ranked results as TSV.

**Golden file**: `golden/search_results.tsv`

Format:
```
query_file	term	rank	doc_id	score
query0000	adverbs	1	270	5.377227
query0000	adverbs	2	41	4.236311
query0000	jester	0
```

Rank 0 with no doc_id/score means no hits for that term.

### Tests

| Test | What it checks | Threshold |
|------|---------------|-----------|
| `test_query_count` | C processes same number of queries as Java | Exact match |
| `test_hit_miss_agreement` | Both agree on hit vs miss per query term | >= 95% |
| `test_top10_doc_overlap` | Same doc_ids in top-10 for queries with hits | >= 90% average overlap |
| `test_ranking_correlation` | Rank order similarity for shared top-10 docs (Kendall tau) | tau >= 0.7 |
| `test_score_proximity` | BM25 scores for same (query, doc) pairs | Relative error <= 5% |
| `test_zero_hit_terms` | Terms with 0 hits in C also have 0 in Java | >= 95% agreement |

### Test Outputs

- `test_outputs/c_search_results.tsv` — parsed from `scratch/lusearch.out0`
- `test_outputs/diff_search.tsv` — per-query: `term, c_top10_docs, java_top10_docs, overlap%`
- `test_outputs/comparison_report.txt`

### Flow

1. Ensure c-luindex index exists (build if needed)
2. Load `golden/search_results.tsv` (or regenerate from Java)
3. Run `./lusearch -s small -t 1` capturing `scratch/lusearch.out0`
4. Parse C results, compare per-query against golden
5. Default: first 10 query files (2560 queries). `--full` runs all 2048 files.

## Test Suite 3: c-sunflow

**Approach**: C-as-golden after manual inspection. No full Java ray tracer — `SunflowRenderer.java` performs structural validation only (verifies scene parameters, outputs expected dimensions).

**Golden files**:
- `golden/render_32x32.ppm` — C output from a verified-correct run
- `golden/render_checksum.json` — `{"resolution": 32, "checksum": "a1f2c3d4"}`
- `golden/metadata.json`

For sunflow, `--regenerate` runs the C benchmark (not Java) and saves as golden after printing a message asking for manual visual inspection.

### Tests

| Test | What it checks | Threshold |
|------|---------------|-----------|
| `test_determinism` | Two C runs produce identical output | Exact byte match |
| `test_image_dimensions` | Output PPM has correct width x height | Exact match |
| `test_non_black` | Rendered image isn't all zeros | >= 10% non-black pixels |
| `test_pixel_agreement` | C output matches golden reference | >= 95% pixels within +/-1 per RGB channel |
| `test_psnr` | Peak signal-to-noise ratio vs golden | >= 30 dB |
| `test_scene_coverage` | Image has diverse colors (walls, objects, shadows) | >= 5 distinct color clusters |

### Test Outputs

- `test_outputs/c_render_32x32.ppm` — current C render (viewable)
- `test_outputs/diff_32x32.ppm` — visual diff highlighting pixel differences
- `test_outputs/comparison_report.txt` — PSNR, % matching pixels, dimensions

### Flow

1. Load `golden/render_32x32.ppm` (or generate from C with `--regenerate`)
2. Run `./sunflow -s small --output <tmp>.ppm`
3. Parse both PPMs as pixel arrays, compare
4. Generate diff image, save all outputs

## Test Suite 4: c-xalan

**Java reference tool**: `XalanTransformer.java` (NEW)

Uses `javax.xml.transform.TransformerFactory` (built into JDK) to run the same XSLT stylesheet (`xmlspec.xsl`) on the same 17 XML input files. Saves resulting HTML per file.

**Golden files**: `golden/transform_outputs/*.html` — one per XML input file.

### Tests

| Test | What it checks | Threshold |
|------|---------------|-----------|
| `test_file_count` | C produces same number of output files | Exact match |
| `test_non_empty` | All C output files are non-empty HTML | All > 0 bytes |
| `test_element_count` | HTML tag count matches per file | Within +/- 10% |
| `test_text_content_overlap` | Extracted text content (stripped tags) overlaps | >= 85% |
| `test_structural_match` | Key structural elements present | >= 90% of Java's tags found in C |
| `test_determinism` | Two C runs produce identical output | Exact match |

### Test Outputs

- `test_outputs/c_transform_*.html` — C HTML outputs (viewable in browser)
- `test_outputs/diff_*.txt` — unified diff per file (whitespace-normalized)
- `test_outputs/comparison_report.txt` — per-file summary

### Flow

1. Load golden HTML files (or regenerate from Java)
2. Run `./xalan -s small` capturing `scratch/*.html` outputs
3. Normalize whitespace in both, compare structure and text content
4. Save all outputs and diffs

## Known Differences (Documented, Not Bugs)

### c-luindex
- C filters 33 English stop words; Lucene 9.x does not
- C uses ASCII-only tokenization; Lucene uses UAX#29 Unicode
- C minimum token length = 2; Lucene has no minimum

### c-lusearch
- Score differences from tokenizer divergence (different term frequencies)
- Tie-breaking order may differ for equal-score documents

### c-sunflow
- Floating-point rounding between C compiler and Java JIT may cause +/-1 pixel differences
- No Java reference renderer — C is self-validated

### c-xalan
- C implements core XSLT subset; Java's `javax.xml.transform` is full-spec
- Whitespace handling and attribute ordering may differ
- Some advanced XSLT features may produce different output structure

## Running

```bash
cd benchmarks

# First time: generate golden files
pytest c-*/test_equivalence.py --regenerate -v

# Subsequent runs
pytest c-*/test_equivalence.py -v                    # all benchmarks
pytest c-luindex/test_equivalence.py -v              # single benchmark
pytest c-lusearch/test_equivalence.py -v --full      # full query set

# Per-benchmark Makefile integration
make -C c-luindex test-equivalence
```

## Dependencies

- Python 3.13+ with pytest
- Java 11+ (for reference tools)
- DaCapo 23.11 JAR (`benchmarks/dacapo-23.11-MR2-chopin.jar`)
- C benchmarks built (`make` in each directory)
- No additional Python packages required (PPM parsing done manually, no numpy/PIL)
