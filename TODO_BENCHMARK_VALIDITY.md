# Benchmark Validity TODO

Based on the `default` size sweep (2026-04-13), only sunflow produces a valid C-vs-Java comparison. This document tracks what's needed to make each benchmark valid.

## Status Summary

| Benchmark | Status | Fix Applied |
|-----------|--------|-------------|
| sunflow   | **Fixed** | Added `-XX:ActiveProcessorCount=1` to Java for threading parity |
| h2        | **Fixed** | Added per-size heap (`default: 1g`, `large: 4g`); I/O variance TBD |
| xalan     | **Optimized** | Template name index, stack-alloc predicates, dom_text_content rewrite |
| zxing     | **Fixed** | Row-step bug in `detect_1d_global_histogram` (was scanning every row) |
| pmd       | **Fixed** | Added ShortVariable, LongVariable, OnlyOneReturn, DataflowAnomalyAnalysis stub |
| luindex   | **Fixed** | Page cache warmup added to harness (`cache_warmup` field) |
| lusearch  | **Fixed** | Small size now uses `index-default` (matches DaCapo); cache warmup added |

---

## 1. sunflow — FIXED: threading parity

**Fix applied:** Added `jvm_args: ["-XX:ActiveProcessorCount=1"]` to sunflow's Java spec in `benchmarks.yaml`. This forces DaCapo to use 1 thread, matching C's single-threaded execution.

**Supporting changes:** Added `jvm_args` and `heap_size` fields to `JavaSpec` in `registry.py`, updated `command_builder.py` to include per-benchmark JVM args.

---

## 2. h2 — FIXED: heap sizing

**Fix applied:** Added `heap_size: {default: "1g", large: "4g"}` to h2's Java spec. The command builder now applies spec-level heap sizes when no explicit `--java-heap-sizes` is passed.

**Remaining:** I/O variance (5-46s across trials) may need more trials or tmpfs to address. The harness's existing median+MAD stats help, but consider `--trials 10` for h2.

---

## 3. xalan — OPTIMIZED: C performance

**Fixes applied:**
- **Template name index** (`xsl_parser.c`, `xsl_transform.c`): Built a hash table mapping element names to template indices at stylesheet parse time. `find_template()` now does O(1) average lookup instead of O(n) linear scan through all templates for every node.
- **Stack-allocated predicate buffer** (`xsl_transform.c`): `match_token()` now uses a 512-byte stack buffer for predicate strings instead of malloc/free on every template match.
- **dom_text_content rewrite** (`xml_parser.c`): Added `dom_text_content_sb()` that appends directly into a StrBuf, eliminating recursive intermediate string allocations.

**Remaining:** Profile on Linux host to verify C is now competitive with Java. If still slower, consider: XPath expression caching, attribute hash table, sibling position caching.

---

## 4. zxing — FIXED: row-step bug

**Fix applied:** `detect_1d_global_histogram()` in `detector_1d.c` was scanning every single row (`row_step = 1`, `max_lines = height`) while Java ZXing uses `height >> 5` stepping with max 15 lines. Fixed to match Java's `OneDReader.doDecode()` behavior:
- `row_step = height >> (try_harder ? 8 : 5)`
- `max_lines = try_harder ? height : 15`

Also fixed: function was ignoring `hints` parameter (cast to void) and hardcoding only 7 of 11 decoders. Now respects format hints and includes all 11 1D decoders.

**Impact:** For a 500px-tall image, this reduces 1D scan work from 500 rows × 14 attempts = 7000 to ~16 rows × 14 = 224 — a **31x reduction** per image that doesn't contain a 1D barcode.

---

## 5. pmd — FIXED: missing rules

**Rules implemented in `rule_engine.c`:**
- **ShortVariable** (java-naming): Flags variables with ≤2 character names in parameters, fields, and local declarations
- **LongVariable** (java-naming): Flags variables with >17 character names
- **OnlyOneReturn** (java-controversial): Flags methods with more than one `return` statement
- **DataflowAnomalyAnalysis** (java-controversial): Stubbed — requires control flow graph analysis beyond text-based rule engine scope

**Integration:** `run_rules()` now checks for `java-naming` and `java-controversial` rulesets and enables the new rules accordingly.

---

## 6. lusearch — FIXED: index mismatch

**Fix applied:** Changed C lusearch `small` size from `../c-luindex/index` to `../c-luindex/index-default` in `lusearch.c`. DaCapo uses `index-default` for all sizes (small, default, large), varying only the query count.

**Note:** The `index-default` index is built by `make index-default` in `c-luindex/`. Ensure it's built before running lusearch benchmarks.

---

## 7. luindex — FIXED: I/O bottleneck

**Fix applied:** Added `cache_warmup` field to `JavaSpec` and harness support in `run_harness.py`. The `_warm_page_cache()` function reads specified files into the OS page cache before the trial loop.

Configured for luindex and lusearch:
```yaml
cache_warmup:
  - "dacapo-23.11-MR2-chopin.jar"
  - "dacapo-23.11-MR2-chopin/dat/luindex/*"
```

---

## Re-run Checklist

After these fixes, re-run the sweep to validate:
```bash
python3 -m perf_harness.run_harness --size default --trials 10 \
    --benchmarks sunflow,h2,xalan,zxing,pmd,lusearch,luindex
```

Expected improvements:
1. **zxing**: All allocators should show similar wall times (7x gap eliminated)
2. **sunflow**: Java should be slower (was faster due to multi-threading advantage)
3. **h2**: Java should complete without OOM
4. **xalan**: C should be competitive with or faster than Java
5. **pmd**: More violations reported at default size (closer to Java PMD output)
6. **lusearch**: Same index for all sizes
7. **luindex**: Consistent trial times (no cold-cache outliers)
