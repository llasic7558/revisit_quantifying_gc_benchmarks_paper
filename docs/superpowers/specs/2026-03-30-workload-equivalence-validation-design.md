# Workload Equivalence Validation Design

**Date**: 2026-03-30
**Status**: Approved

## Purpose

Strengthen the benchmark equivalence test suites to verify that C benchmarks genuinely replicate the work done by their Java DaCapo counterparts. Adds two layers of validation beyond output comparison:

1. **Operation counters** — Semantic metrics proving the same algorithmic work is performed
2. **Allocation profile comparison** — Side-by-side C vs Java memory behavior with documented C structural advantages

Also closes the sunflow gap by adding a Java reference ray tracer.

## Scope

- Extend all 4 C benchmarks (c-luindex, c-lusearch, c-sunflow, c-xalan) with operation counters
- Extend all 3 existing Java reference tools with operation counters and JSON output
- Create new `JavaSunflow.java` minimal ray tracer
- Upgrade c-sunflow equivalence tests from C-as-golden to Java comparison
- Add 4 new `test_*_workload.py` test files
- Extend `conftest.py` with JSON stats loading and ratio helpers

## Architecture

### JSON Stats Format

Both C and Java produce a common `workload_stats.json`:

```json
{
  "benchmark": "luindex",
  "language": "c",
  "counters": {
    "documents_parsed": 500,
    "tokens_generated": 1614498,
    "unique_terms": 69861,
    "posting_entries": 2847103,
    "input_bytes_read": 9437184
  },
  "allocation": {
    "total_allocs": 1614498,
    "total_bytes": 50224883,
    "total_frees": 1572445,
    "size_distribution": {
      "0-16": 1370789,
      "17-64": 122979,
      "65-256": 79953,
      "257+": 40777
    }
  }
}
```

C benchmarks write this via an extended `--alloc-stats` that also dumps JSON to a specified path. Java reference tools write it alongside their existing outputs.

### Per-Benchmark Operation Counters

#### c-luindex / LuceneTermDumper

| Counter | What it measures | Expected relationship |
|---------|-----------------|----------------------|
| `documents_parsed` | Input documents processed | Exact match |
| `tokens_generated` | Total tokens after tokenization | C ~= Java (±20%, tokenizer diffs) |
| `unique_terms` | Distinct terms in index | C > Java (ASCII splitting creates extras) |
| `posting_entries` | Total (term, doc_id) pairs inserted | Within 15% |
| `input_bytes_read` | Total bytes of input text | Exact match |

#### c-lusearch / LuceneSearcher

| Counter | What it measures | Expected relationship |
|---------|-----------------|----------------------|
| `queries_executed` | Total query terms searched | Exact match |
| `terms_looked_up` | Index lookups performed | Exact match |
| `documents_scored` | BM25 scores computed | Within 30% (different indexes) |
| `results_collected` | Top-K results gathered | Within 30% |

#### c-sunflow / JavaSunflow (new)

| Counter | What it measures | Expected relationship |
|---------|-----------------|----------------------|
| `rays_cast` | Total rays (primary + shadow + reflection) | Within 5% (same scene) |
| `ray_triangle_tests` | Ray-triangle intersection tests | Within 10% (BVH diffs) |
| `ray_sphere_tests` | Ray-sphere intersection tests | Exact match (same spheres) |
| `pixels_shaded` | Pixels with non-trivial shading | Exact match (same resolution) |
| `bvh_nodes_traversed` | BVH tree nodes visited | Within 20% (different builds) |

#### c-xalan / XalanTransformer

| Counter | What it measures | Expected relationship |
|---------|-----------------|----------------------|
| `transforms_executed` | Total XML→HTML transforms | Exact match |
| `xml_nodes_visited` | DOM nodes traversed | Within 30% (different engines) |
| `templates_matched` | XSLT template applications | Within 40% (subset vs full) |
| `output_chars_written` | Total characters of HTML output | Within 50% (structural diffs) |

### Allocation Profile Comparison

For each benchmark, a comparison report documents C vs Java allocation behavior:

```
=== Allocation Profile Comparison: luindex ===
                        C               Java            Ratio    Note
Total allocations:      1,614,498       2,847,000       0.57x    C has no iterator/wrapper objects
Total bytes:            50,224,883      182,400,000     0.28x    No 16-byte object headers in C
Small objects (<=64B):  88.5%           72.3%           —        C strings are raw, Java has String+char[]

C Structural Advantages:
  - No object headers (saves 16 bytes per allocation)
  - No String wrapper (C uses char*, Java uses String + backing char[])
  - Hash entries are 24 bytes (C) vs ~48 bytes (Java HashMap.Node)
  - Posting arrays use realloc (in-place growth), Java copies on resize
```

Allocation tests assert:
1. Both sides allocate a non-trivial amount (proving real work)
2. C allocates fewer bytes than Java (expected, no object headers)
3. C/Java byte ratio is between 0.1x and 0.8x (documented range)
4. Report is saved to `test_outputs/` for thesis use

### Java Allocation Tracking

Each Java reference tool adds counters directly in the code — no bytecode instrumentation. For each `new` object or array creation within benchmark-critical paths, a counter increments. Object sizes are estimated based on Java object layout (16-byte header + fields aligned to 8 bytes).

### JavaSunflow.java — Minimal Ray Tracer

A ~400-500 line Java program that renders the exact same Cornell box scene as c-sunflow.

**Scene** (hardcoded, matching C's `scene.c`):
- 5 walls: red left, green right, white back/ceiling/floor
- 2 Utah teapots (triangle meshes)
- 2 glass spheres
- 1 area light
- Camera at (2.5, 2.5, 9.5), looking at (2.5, 2.0, 2.5), FOV 45

**Algorithm** (matching C's `render.c`):
- Whitted ray tracing: primary rays, shadow rays, reflection/refraction
- BVH acceleration structure
- Lambertian diffuse + Blinn-Phong specular + Fresnel for glass
- Same shadow sample count and max recursion depth as C defaults

**Output**:
- PPM image (P6 format, same as C)
- `workload_stats.json` with all counters from Section 2

**Key documented difference**: Vec3 and Ray are heap-allocated objects in Java (idiomatic) vs stack-allocated in C. Java generates millions of tiny Vec3 allocations that don't exist in C. This is the most important structural advantage to document.

**No external dependencies** — pure `java.io`, all math inline.

### Sunflow Equivalence Upgrade

With `JavaSunflow.java`, c-sunflow switches from C-as-golden to Java comparison:

- Golden PPM generated by Java ray tracer (not C)
- `test_pixel_agreement` compares C vs Java render, tolerance +/-2 per RGB channel
- `test_psnr` threshold lowered to 25 dB (floating-point rounding diffs expected)
- `test_determinism` unchanged (C vs C)
- New `test_image_visual_similarity` — histogram-based brightness comparison

Pixel agreement threshold: 85% (loosened from 95% to account for C compiler vs Java JIT floating-point rounding).

## File Structure

### New Files

| File | Responsibility |
|------|----------------|
| `benchmarks/c-sunflow/JavaSunflow.java` | Java reference ray tracer with operation counters |
| `benchmarks/c-luindex/test_luindex_workload.py` | Workload + allocation comparison tests |
| `benchmarks/c-lusearch/test_lusearch_workload.py` | Workload + allocation comparison tests |
| `benchmarks/c-sunflow/test_sunflow_workload.py` | Workload + allocation comparison tests |
| `benchmarks/c-xalan/test_xalan_workload.py` | Workload + allocation comparison tests |

### Modified Files

| File | Changes |
|------|---------|
| `benchmarks/conftest.py` | Add JSON stats loading, ratio assertion helpers, allocation comparison utilities |
| `benchmarks/c-luindex/LuceneTermDumper.java` | Add operation counters + JSON stats output |
| `benchmarks/c-lusearch/LuceneSearcher.java` | Add operation counters + JSON stats output |
| `benchmarks/c-xalan/XalanTransformer.java` | Add operation counters + JSON stats output |
| `benchmarks/c-sunflow/test_sunflow_equivalence.py` | Switch golden from C to Java, adjust thresholds |
| C benchmark sources (`luindex.c`, `lusearch.c`, `sunflow.c`, `xalan.c`) | Extend `--alloc-stats` to write `workload_stats.json` |

## Test Structure

### Workload Tests (per benchmark)

| Test | What it checks | Assertion |
|------|---------------|-----------|
| `test_workload_exact_counters` | Counters that must match exactly (doc count, query count, etc.) | Exact match |
| `test_workload_toleranced_counters` | Counters with known diffs (tokens, postings, etc.) | Within documented tolerance |
| `test_workload_operation_ratio` | All counters produce a ratio within documented bounds | Ratio in expected range |

### Allocation Profile Tests (per benchmark)

| Test | What it checks | Assertion |
|------|---------------|-----------|
| `test_allocation_nontrivial` | Both C and Java allocate substantial amounts | Both > 1000 allocs and > 100KB |
| `test_allocation_c_leaner` | C allocates fewer bytes than Java | C bytes < Java bytes |
| `test_allocation_ratio_in_range` | C/Java byte ratio within documented range | 0.1x <= ratio <= 0.8x |
| `test_allocation_report_generated` | Comparison report saved for thesis | File exists in test_outputs/ |

### Running

```bash
cd benchmarks

# Workload tests only
pytest c-*/test_*_workload.py --regenerate -v

# All tests (equivalence + workload)
pytest c-*/test_*_equivalence.py c-*/test_*_workload.py --regenerate -v

# Single benchmark
pytest c-luindex/test_luindex_workload.py --regenerate -v
```

## C Structural Advantages (Documented Per Benchmark)

### All Benchmarks
- No 16-byte object header per allocation
- No garbage collector metadata (mark bits, forwarding pointers)
- `realloc()` for in-place growth vs Java's copy-on-resize
- No finalization or reference processing overhead

### c-luindex
- `char*` strings vs Java's `String` (object header + char[] backing array = 2 allocations per string)
- Hash table entries: ~24 bytes (C struct) vs ~48 bytes (Java `HashMap.Node`)
- Posting lists: contiguous array with `realloc` vs Java `ArrayList` with boxing

### c-lusearch
- Stack-allocated `ScoredDoc` arrays vs Java's heap-allocated `ScoreDoc` objects
- Direct binary search on sorted array vs Java's `TreeMap` abstraction layers
- Per-query collector reuse in C vs fresh allocation per query in Java

### c-sunflow
- **Vec3 and Ray on stack** — This is the dominant difference. Java allocates millions of Vec3/Ray objects on the heap. C never allocates these at all (stack variables, passed by value). This alone accounts for 90%+ of Java's extra allocations.
- BVH nodes: flat array in C vs linked objects in Java
- Framebuffer: single `malloc(w*h*3)` vs Java's `BufferedImage` with multiple backing arrays

### c-xalan
- DOM nodes: flat structs with child pointers vs Java's deep `Node` class hierarchy
- String buffers: `realloc`-grown `char*` vs Java's `StringBuilder` with copy-on-grow
- Template matching: simple function dispatch vs Java's polymorphic `Transformer` hierarchy

## Dependencies

- Python 3.13+ with pytest
- Java 11+ (for reference tools)
- DaCapo 23.11 JAR (for Lucene JARs)
- C benchmarks built with `make`
- No additional Python or Java packages required
