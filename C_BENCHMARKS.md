# DaCapo → C Benchmark Ports

C implementations of DaCapo Java benchmarks for the Hertz & Berger (OOPSLA 2005) replication study. Each benchmark serves as a ground-truth **explicit memory management baseline** — identical algorithms using native `malloc`/`free`, compared against Java with GC and Java with Oracle GC (malloc/free guided by oracle).

## Benchmarks

| Benchmark | Java Original | C Implementation | Lines | Tests |
|-----------|--------------|-----------------|-------|-------|
| **c-luindex** | Lucene text indexing | Inverted index with chained hash table + Lucene 9.7.0 StandardAnalyzer transliteration (byte-identical tokens) | 2,786 | 7 |
| **c-lusearch** | Lucene text search | BM25 scoring, top-N min-heap, binary search on sorted index | 1,107 | 3 (13 tests) |
| **c-sunflow** | Sunflow ray tracer | Whitted ray tracing, BVH, Cornell box, teapots + glass spheres | 1,538 | 3 (11 tests) |
| **c-xalan** | Xalan XSLT processor | XML DOM parser, XSLT template engine, HTML serializer | 1,912 | 2 (14 tests) |
| **c-h2** | H2 TPC-C database | SQLite-backed C SQL engine, 9 TPC-C tables, 8 DaCapo transaction buckets | 2,703 | 3 (21 tests) |
| **c-graphchi** | GraphChi ALS matrix factorization | GraphChi-Java binary shard reader (`.adj` variable-length + zlib `.e4B`), sliding-window engine with sub-interval batching + async prefetch, chunked work-stealing, per-vertex Cholesky solve | 1,968 | 8 |
| **c-biojava** | BioJava AAProperties | Streaming FASTA reader with BioJava `cleanSequence` semantics, 10 physico-chemical property calculators (MW, ext, abs, instab, aliph, GRAVY, pI, NetCh@7, comp×20), `Math.round`-style HALF-UP formatter matching `Double.toString` | 950 | 5 (~50 tests) |
| **Total** | | | **15,248** | **154 tests** |

## Allocation Profiles

| Benchmark | Size | Allocations | Bytes | Time | Pattern |
|-----------|------|------------|-------|------|---------|
| c-luindex | small | 412K | 48.7 MB | ~0.8s | Hash-entry insertion dominant; zero per-token heap churn (CharTermAttribute buffer reused) |
| c-luindex | default | 2.18M | 436 MB | ~10s | 6K docs, 505K unique terms |
| c-lusearch | small | 148K | 5.7 MB | 2ms | Top-N heaps per query term |
| c-lusearch | default | 2.2M | 63 MB | 514ms | 524K queries, heavy alloc/free churn |
| c-sunflow | small | 26 | 0.5 MB | 13ms | Stack math, heap geometry only |
| c-sunflow | default | 26 | 3.1 MB | 3.9s | Compute-bound (ray tracing on stack) |
| c-xalan | small | 9.2M | 582 MB | 2.9s | DOM nodes + result trees, 271K/transform |
| c-h2 | small | SQLite internal | SQLite-managed | ~6s | SQL schema population + prepared-statement TPC-C-like transactions |
| c-graphchi | small | 97K | 84 MB | 30ms | Per-vertex XtX/Xty (20×20 doubles) + per-sub-interval ChiVertex containers |
| c-graphchi | default | 4.2M | 3.6 GB | 1.2s | Same pattern, scaled with edge count; 21 MB peak |

## Architecture

All benchmarks follow the same patterns:

```
benchmarks/
├── c-luindex/          # Text indexing (builds inverted index)
├── c-lusearch/         # Text search (queries c-luindex index with BM25)
├── c-sunflow/          # Ray tracing (Cornell box, Whitted shading)
└── c-xalan/            # XSLT transformation (XML → HTML via templates)
```

Each benchmark directory contains:
- `*.h` — Data structures, prototypes, allocation tracking macros
- `*.c` — Implementation modules
- `alloc_track.c` — Shared allocation tracking (malloc/free counts, size buckets)
- `Makefile` — Build system with allocator variant detection
- `benchmark.sh` — Head-to-head C vs Java DaCapo comparison
- `test_*_main.c` — Unit tests

### Shared Conventions

- **C11** with `-O2 -Wall -Wextra -Wpedantic`
- **Allocation tracking**: `TRACKED_MALLOC`/`TRACKED_FREE` macros, enabled with `--alloc-stats`
- **Allocator variants**: Auto-detects mimalloc, jemalloc, tcmalloc via `pkg-config`; build with `make allocator-variants`
- **Size presets**: `-s small|default|large` matching DaCapo sizes
- **Threading**: `-t N` with pthreads (lusearch: query set partitioning; sunflow: work-stealing tiles; xalan: rep partitioning)
- **Deterministic output**: Checksums and/or file output for validation
- **Iterations**: `-n N` for benchmark warmup/averaging

## Quick Start

```bash
# Build all benchmarks
for d in c-luindex c-lusearch c-sunflow c-xalan c-h2; do
    (cd $d && make && make test)
done

# Setup data (DaCapo files)
(cd c-luindex && make setup-data)
(cd c-lusearch && make setup-data)
(cd c-xalan && make setup-data)

# Build the luindex index (required by lusearch)
(cd c-luindex && ./luindex -s small)

# Run benchmarks
(cd c-luindex && ./luindex -s small --alloc-stats)
(cd c-lusearch && ./lusearch -s small --alloc-stats)
(cd c-sunflow && ./sunflow -s small --alloc-stats --output scratch/out.ppm)
(cd c-xalan && ./xalan -s small --alloc-stats)
(cd c-h2 && ./h2 -s small --alloc-stats)

# Run with alternative allocators
(cd c-luindex && make allocator-variants && ./luindex_mimalloc -s small)

# Head-to-head comparison
(cd c-lusearch && ./benchmark.sh small 3 1)
```

## Benchmark Details

### c-luindex (Text Indexing)

Ports DaCapo's Lucene indexing benchmark. Reads Wikipedia articles in line-doc format, tokenizes with stop word filtering, builds an inverted index (chained hash table), writes binary index to disk.

- **Input**: Wikipedia articles from DaCapo (`small`: 500 articles, 8.6 MB)
- **Output**: Binary inverted index + optional term dump TSV
- **Allocation pattern**: 85% of allocations are ≤16 bytes (token strings, hash entries)
- **Validated**: 99.9% vocabulary overlap with Java Lucene

### c-lusearch (Text Search)

Ports DaCapo's Lucene search benchmark. Loads the binary index built by c-luindex, runs BM25-scored term queries from DaCapo's query files, writes per-thread ranked results.

- **Input**: c-luindex binary index + DaCapo query files (256 terms/file, up to 2048 files)
- **Scoring**: BM25 with Lucene 9.x defaults (k1=1.2, b=0.75)
- **Collection**: Min-heap top-N per query term (default N=10)
- **Validation**: Strict ordered TSV comparison against `LuceneSearcher.java` using the two-file default corpus, all 2,048 query files, and a fresh c-luindex index whose complete `index.meta.json` provenance is checked
- **Allocation pattern**: Per-query heap alloc/free creates high churn

### c-sunflow (Ray Tracing)

Ports DaCapo's Sunflow rendering benchmark. Whitted-style ray tracer rendering a Cornell box scene with two Utah teapots (tessellated from Bezier patches) and two glass spheres.

- **Scene**: Cornell box (5 walls) + 2 teapots (~2K triangles) + 2 glass spheres + area light
- **Shading**: Diffuse (Lambertian), specular (Blinn-Phong), shadows (area light sampling), reflection, refraction (Snell's law + Fresnel)
- **Acceleration**: BVH with midpoint/median split (~1,400 nodes)
- **Threading**: Work-stealing via atomic tile cursor (32×32 pixel tiles)
- **Output**: PPM image + FNV-1a checksum
- **Key insight**: All math (Vec3, Ray) lives on the stack — idiomatic C. In Java these are heap-allocated, creating the 10K+ bytes/usec allocation rate.

### c-xalan (XSLT Transformation)

Ports DaCapo's Xalan XSLT benchmark. Parses 17 XForms specification XML files into DOM trees, applies the `xmlspec.xsl` stylesheet (135 templates) to produce HTML output.

- **XML Parser**: Recursive descent, handles attributes, entities, CDATA, comments, DOCTYPE
- **Default XSLT Engine**: `--engine subset` — benchmark-specific core subset with template matching, apply-templates, value-of, for-each, if, choose/when/otherwise, attribute, call-template, literal result elements; this remains the allocation/performance baseline.
- **Compatibility Engine**: `--engine libxslt` — optional libxml2/libxslt-backed full XSLT 1.0/XPath 1.0 backend for correctness beyond the DaCapo subset. If libxml2/libxslt are not available at build time, the binary still builds and reports that this engine is unsupported.
- **XPath**: Element names, @attributes, child paths, predicates, text(), union (|)
- **Allocation pattern**: Heaviest of all benchmarks — 271K allocations per transform (DOM parse + result tree build + serialize + free)

### c-h2 (TPC-C Database)

Ports DaCapo's H2 benchmark TPC-C workload. The default implementation is an in-memory SQLite-backed C SQL engine with 9 TPC-C tables and DaCapo's 8 transaction buckets (New Order, New Order rollback, Payment by name/ID, Order Status by name/ID, Delivery schedule, Stock Level). The earlier direct B-tree kernel remains available as `--engine btree` for comparison.

- **Schema**: 9 tables (Warehouse, District, Customer, History, Order, NewOrder, OrderLine, Item, Stock)
- **Indexes**: SQLite primary keys and secondary indexes for customer-name/order access
- **Transaction mix**: Source-backed by DaCapo/Derby `Submitter.TX_CUM_PROB` and `OERandom`; `make test-validation` checks `small` and `default` detailed transaction counts against `DaCapoH2TxnOracle.java`.
- **State validation**: `--state-stats` emits table counts, key aggregates, and deterministic ordered hashes for small/default validation.
- **Fidelity label**: SQLite-backed C port of DaCapo H2's TPC-C-like workload; not a byte-for-byte H2/JDBC internal-behavior port. See `c-h2/FIDELITY.md`.



### c-graphchi (GraphChi ALS Matrix Factorization) — Phase 1

Ports DaCapo's `graphchi` benchmark — `edu.cmu.graphchi.apps.ALSMatrixFactorization` on Netflix Prize ratings, executed via GraphChi-Java's sliding-window out-of-core graph engine. **Phase 1 status: engine + ALS, `small` and `default` validated.**

- **Input** (Phase 1): `netflix_mm_10K` (small, 9789 × 8, 10K ratings) and `netflix_mm_1M` (default, 284,808 × 241, 1M ratings) from `dat/graphchi/`. The C port reads GraphChi-Java's pre-sharded binary files directly (`.adj` + `.e4B` zlib-compressed blocks + `.intervalsjava`), matching what Java DaCapo does (the source `.mm` files for these sizes are empty — Java never reads them).
- **Pipeline**: chi_binary (pre-sharded binary load) → sliding-window engine with sub-interval batching + async edge-data prefetch → chunked work-stealing ALS updates → DaCapo-compatible digest line.
- **ALS constants** (verified by disassembling `graphchi-0.2.2.jar`): `D=20`, `niters=5`, `λ=0.065`, Cholesky solve on a 20×20 SPD matrix per vertex with per-update workspace malloc/free (mirrors Java's `new BlockRealMatrix(D,D)` + `new ArrayRealVector(D)`).
- **Binary adj format** (reverse-engineered from `MemoryShard.loadAdjChunk`): per source vertex, 1-byte count (0–254, or 255 marker for 4-byte count), then count * 4-byte little-endian dst IDs. Count=0 + 1-byte skip encodes a run of vertices with no edges in this shard. Edge weights in `.e4B` zlib blockdir are paired with (src, dst) in decode order.
- **Validation**: DaCapo stdout digest gate (exact match: `6a08dea2...` for small, `126f6aea...` for default) + per-iter RMSE match against committed golden + self-determinism (two runs produce identical factor matrices). Cross-validation against Java reference is not viable because `setEnableDeterministicExecution(false)` — see `c-graphchi/reference-java/README.md`.
- **Phase 1 scope**: 8 unit test binaries, golden RMSE + digest files for small and default, full validation harness via `make test-validation`.

Phase 2 (separate plan) would add the `large` size (99M ratings), on-the-fly sharding from `.mm` as an alternative methodology, and prefetch hardening. See `docs/superpowers/specs/2026-04-17-c-graphchi-design.md`.

### c-biojava (BioJava AAProperties)

Ports DaCapo's `biojava` benchmark — `org.biojava.nbio.aaproperties.CommandPrompt` running with the `-a` flag to compute 10 physico-chemical properties for each protein sequence in a FASTA file. **All three sizes (small, default, large) are byte-identical to the Java reference.**

- **Input**: protein FASTA (small: `PF00104_small.fasta`, 172 KB) and 16S rRNA aligned FASTA (default: 22 MB, large: 244 MB). The 16S inputs are deliberate: BioJava's compound set treats `A/C/G/T` as canonical amino acids, and the C port faithfully reproduces this quirk.
- **Pipeline**: streaming FASTA reader with `cleanSequence` (replace non-canonical chars with `-`) → per-record property computation reading `constraints.c` tables generated from BioJava via reflection → CSV writer with `Math.round`-style rounding.
- **Properties computed**: molecular weight, absorbance/extinction (reduced + oxidized), Guruprasad instability index (DIWV dipeptide matrix), Ikai aliphatic index, Kyte-Doolittle GRAVY, Expasy isoelectric point (bisection on [0,14], tol 1e-4), net charge at pH 7, 20-AA composition.
- **Validation**: byte-identical CSV output against Java `AAProperties-jar-with-dependencies.jar` reference at all three sizes (`make test-equivalence`). pI uses the Expasy first/last-char scan (25-char window cap) reproduced exactly from `getIsoelectricPointExpasy` bytecode. Net charge uses literal `charAt(0)`/`charAt(length-1)`, matching Java's behaviour for gap-prefixed/suffixed sequences.
- **Constants extraction**: `ExtractConstraints.java` walks `Constraints` and `PeptidePropertiesImpl` via reflection to dump exact Java double values into `constraints.c` (with `Double.toString` precision to ensure round-trip fidelity).

See `docs/superpowers/specs/2026-04-18-c-biojava-design.md`.

## DaCapo Validation Status

| Benchmark | Direct DaCapo Comparison | Validation Method | Fidelity |
|-----------|--------------------------|-------------------|----------|
| c-zxing | **100% decode match** | `test_zxing_equivalence.py` vs Java ZXing | 22/22 images, 18/18 text |
| c-xalan | **100% text overlap** | `test_xalan_equivalence.py` vs golden HTML | Default `subset` backend is exact on DaCapo xmlspec normalized output; optional `libxslt` backend provides full XSLT 1.0/XPath 1.0 compatibility checks |
| c-h2 | **DaCapo transaction mix + state summary** | `make test-validation` vs `DaCapoH2TxnOracle` + `--state-stats` | Exact 8-bucket transaction counts for small/default; SQLite-backed SQL state summaries and deterministic hashes |
| c-lusearch | **Strict default ranked-output match** | `test_lusearch_equivalence.py` vs Lucene | Default two-file index and all 2,048 query files: exact query stream, hit/miss, ranked doc IDs, and BM25 scores on matching provenance; allocation-divergent caveat remains |
| c-sunflow | **100% pixel match** | `test_sunflow_equivalence.py` vs golden PPM | Identical rendered image |
| c-luindex | **Term match** | `test_luindex_equivalence.py` vs Lucene | Same indexed terms |
| c-graphchi | **DaCapo digest match** | `test_graphchi_equivalence.py` | Exact stdout digest for small + default (RMSE not cross-validated — Java is non-deterministic) |
| c-biojava | **Byte-identical CSV** | `test_biojava_equivalence.py` vs Java AAProperties reference | All 3 sizes (small/default/large) match exactly |
