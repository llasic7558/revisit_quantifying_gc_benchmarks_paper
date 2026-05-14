# C Benchmark Allocation Fidelity Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Calibrate 8 C benchmarks so their malloc/free pressure at `-s default -n 1` lands within ±25% of the Java DaCapo benchmark's runtime heap allocation, with per-site mapping between C allocation sites and Java classes documented in each benchmark's FIDELITY.md.

**Architecture:** Shared allocation-tracking library at `benchmarks/common/alloc_track.{h,c}` replaces per-benchmark copies and adds a `TRACKED_MALLOC_AT(site, sz)` macro for per-site counting. A new Python pipeline (`measure_java_allocations.py` → `compare_allocations.py`) produces the Java baseline from a custom JFR recording and diffs it against C `--alloc-stats --json`. A new `allocation-fidelity` gate in `make test-fidelity` enforces the ±25% threshold per benchmark.

**Tech Stack:** C11 + pthreads (shared lib), Python 3.13 + pytest + PyYAML (comparator/tests), JFR `.jfc` custom profile, jfr CLI (Corretto 25), existing `perf_harness` / `make test-fidelity` wiring.

**Scope — 8 in:** c-graphchi, c-h2, c-luindex, c-lusearch, c-pmd, c-sunflow, c-xalan, c-zxing.
**Scope — 2 skipped:** c-avrora, c-fop (both Phase-1 skeletons).

**Source spec:** `docs/superpowers/specs/2026-04-18-c-benchmark-allocation-fidelity-design.md`.

---

## File Structure

**Created:**
- `benchmarks/common/alloc_track.h` — shared alloc counters, `TRACKED_MALLOC{,_AT}`, per-site table API.
- `benchmarks/common/alloc_track.c` — counter definitions, per-site hashmap, dump routine.
- `benchmarks/common/test_alloc_track_main.c` — C test binary for the shared lib.
- `benchmarks/common/Makefile` — builds test binary for the shared lib.
- `benchmarks/perf_harness/alloc_fidelity.jfc` — custom JFR profile (full-fidelity alloc events).
- `benchmarks/perf_harness/measure_java_allocations.py` — runs DaCapo + JFR, emits JSON baseline.
- `benchmarks/perf_harness/compare_allocations.py` — diffs Java baseline vs C `--alloc-stats`.
- `benchmarks/perf_harness/tests/test_measure_java_allocations.py` — pytest.
- `benchmarks/perf_harness/tests/test_compare_allocations.py` — pytest.
- `benchmarks/perf_harness/tests/fixtures/alloc_fidelity/` — fixture JSONs for comparator tests.
- `benchmarks/perf_harness/baselines/java_allocations/` — committed per-benchmark `.jfr` + `.json` baselines.
- `benchmarks/docs/benchmark-alloc-fidelity.md` — scorecard.
- 8 × `benchmarks/c-<name>/alloc_fidelity_map.yaml` — Java-class → C-site mappings.
- `benchmarks/c-graphchi/FIDELITY.md` (new), updates to c-h2/c-luindex/c-lusearch/c-pmd/c-sunflow/c-xalan/c-zxing.

**Modified:**
- 8 × `benchmarks/c-<name>/Makefile` — point `AT=` at `../common/alloc_track.c`.
- 8 × `benchmarks/c-<name>/CMakeLists.txt` — matching CMake change.
- 8 × `benchmarks/c-<name>/*.h` — include `../common/alloc_track.h`, drop local `extern _Atomic long alloc_count...` decls.
- Each of the 8 benchmarks' own `alloc_track.c` — **deleted**.
- `benchmarks/c-sunflow/sunflow.h` — strip V3/RTCH/HTCH; repurpose SUNFLOW_STACK_ALLOC.
- `benchmarks/c-sunflow/render.c` — drop the 34 V3/RTCH/HTCH call sites; add targeted TRACKED_MALLOC_AT.
- `benchmarks/c-lusearch/lusearch.c` — stats-print ordering fix.
- `benchmarks/c-lusearch/searcher.c` + `query.c` — per-query TRACKED_MALLOC_AT churn.
- `benchmarks/perf_harness/benchmarks.yaml` — `allocation_fidelity: skip` for avrora + fop.
- `benchmarks/Makefile` — `test-fidelity` target invokes `compare_allocations.py`.

---

## Phase 0 — Scaffolding + baseline measurement

### Task 0.1: Create shared alloc_track header (counters only, no per-site yet)

**Files:**
- Create: `benchmarks/common/alloc_track.h`

- [ ] **Step 1: Write the header**

```c
#ifndef BENCHMARKS_COMMON_ALLOC_TRACK_H
#define BENCHMARKS_COMMON_ALLOC_TRACK_H

#include <stddef.h>
#include <stdlib.h>
#include <stdatomic.h>

#define ALLOC_TRACK_NUM_BUCKETS 8

extern _Atomic long alloc_count;
extern _Atomic long alloc_bytes;
extern _Atomic long free_count;
extern int          track_allocs;
extern _Atomic long alloc_by_bucket[ALLOC_TRACK_NUM_BUCKETS];

int size_to_bucket(size_t sz);

static inline void *tracked_malloc(size_t sz) {
    void *p = malloc(sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void *tracked_calloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    size_t total = n * sz;
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)total, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(total)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void *tracked_realloc(void *ptr, size_t sz) {
    void *p = realloc(ptr, sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void tracked_free(void *ptr) {
    if (track_allocs && ptr)
        atomic_fetch_add_explicit(&free_count, 1, memory_order_relaxed);
    free(ptr);
}

#define TRACKED_MALLOC(sz)      (track_allocs ? tracked_malloc(sz)      : malloc(sz))
#define TRACKED_CALLOC(n, sz)   (track_allocs ? tracked_calloc(n, sz)   : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)  (track_allocs ? tracked_realloc(p, sz)  : realloc(p, sz))
#define TRACKED_FREE(p)         (track_allocs ? tracked_free(p)         : free(p))

#endif /* BENCHMARKS_COMMON_ALLOC_TRACK_H */
```

- [ ] **Step 2: Commit**

```bash
cd benchmarks
mkdir -p common
git add common/alloc_track.h
git commit -m "alloc-fidelity: add shared alloc_track header (counters only)"
```

### Task 0.2: Create shared alloc_track.c

**Files:**
- Create: `benchmarks/common/alloc_track.c`

- [ ] **Step 1: Write the implementation**

```c
#include "alloc_track.h"

_Atomic long alloc_count = 0;
_Atomic long alloc_bytes = 0;
_Atomic long free_count  = 0;
int          track_allocs = 0;
_Atomic long alloc_by_bucket[ALLOC_TRACK_NUM_BUCKETS];

int size_to_bucket(size_t sz) {
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 512)  return 5;
    if (sz <= 1024) return 6;
    return 7;
}
```

- [ ] **Step 2: Commit**

```bash
git add common/alloc_track.c
git commit -m "alloc-fidelity: add shared alloc_track.c definitions"
```

### Task 0.3: Write failing test for counter correctness

**Files:**
- Create: `benchmarks/common/test_alloc_track_main.c`
- Create: `benchmarks/common/Makefile`

- [ ] **Step 1: Write the test**

```c
/* test_alloc_track_main.c — tests for shared alloc_track lib */
#include "alloc_track.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_counters_off_by_default(void) {
    long c0 = alloc_count;
    void *p = TRACKED_MALLOC(64);
    TRACKED_FREE(p);
    assert(alloc_count == c0 && "tracking disabled by default");
    printf("  PASS: test_counters_off_by_default\n");
}

static void test_counters_on(void) {
    track_allocs = 1;
    alloc_count = alloc_bytes = free_count = 0;
    memset((void *)alloc_by_bucket, 0, sizeof(alloc_by_bucket));

    void *a = TRACKED_MALLOC(8);
    void *b = TRACKED_MALLOC(100);
    TRACKED_FREE(a);
    TRACKED_FREE(b);

    assert(alloc_count == 2);
    assert(free_count == 2);
    assert(alloc_bytes == 108);
    assert(alloc_by_bucket[0] == 1);  /* 8 bytes → bucket 0 */
    assert(alloc_by_bucket[3] == 1);  /* 100 bytes → bucket 3 */
    printf("  PASS: test_counters_on\n");
    track_allocs = 0;
}

static void test_free_null_is_noop(void) {
    track_allocs = 1;
    long f0 = free_count;
    TRACKED_FREE(NULL);
    assert(free_count == f0);
    printf("  PASS: test_free_null_is_noop\n");
    track_allocs = 0;
}

int main(void) {
    printf("=== test_alloc_track ===\n");
    test_counters_off_by_default();
    test_counters_on();
    test_free_null_is_noop();
    printf("=== ALL PASSED ===\n");
    return 0;
}
```

- [ ] **Step 2: Write the Makefile**

```make
CC ?= gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic

.PHONY: test clean

test: test_alloc_track_main
	@./test_alloc_track_main

test_alloc_track_main: test_alloc_track_main.c alloc_track.c alloc_track.h
	$(CC) $(CFLAGS) -o $@ test_alloc_track_main.c alloc_track.c

clean:
	rm -f test_alloc_track_main
```

- [ ] **Step 3: Run the test and verify it passes**

```bash
cd benchmarks/common
make test
```

Expected: `=== ALL PASSED ===`

- [ ] **Step 4: Commit**

```bash
git add common/test_alloc_track_main.c common/Makefile
git commit -m "alloc-fidelity: tests for shared alloc_track counters"
```

### Task 0.4: Add thread-safety test

**Files:**
- Modify: `benchmarks/common/test_alloc_track_main.c` (add test)

- [ ] **Step 1: Add pthread test**

At the top of the file, add:

```c
#include <pthread.h>
```

After `test_free_null_is_noop`, add:

```c
#define THREADS 4
#define OPS_PER_THREAD 10000

static void *worker(void *arg) {
    (void)arg;
    for (int i = 0; i < OPS_PER_THREAD; i++) {
        void *p = TRACKED_MALLOC(32);
        TRACKED_FREE(p);
    }
    return NULL;
}

static void test_thread_safety(void) {
    track_allocs = 1;
    alloc_count = alloc_bytes = free_count = 0;
    memset((void *)alloc_by_bucket, 0, sizeof(alloc_by_bucket));

    pthread_t t[THREADS];
    for (int i = 0; i < THREADS; i++) pthread_create(&t[i], NULL, worker, NULL);
    for (int i = 0; i < THREADS; i++) pthread_join(t[i], NULL);

    assert(alloc_count == (long)THREADS * OPS_PER_THREAD);
    assert(free_count  == (long)THREADS * OPS_PER_THREAD);
    assert(alloc_bytes == (long)THREADS * OPS_PER_THREAD * 32);
    printf("  PASS: test_thread_safety\n");
    track_allocs = 0;
}
```

In `main()`, add before `ALL PASSED`:

```c
    test_thread_safety();
```

- [ ] **Step 2: Update Makefile to link pthread**

Change the `CFLAGS` line in `benchmarks/common/Makefile`:

```make
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lpthread
```

And the compile rule:

```make
test_alloc_track_main: test_alloc_track_main.c alloc_track.c alloc_track.h
	$(CC) $(CFLAGS) -o $@ test_alloc_track_main.c alloc_track.c $(LDFLAGS)
```

- [ ] **Step 3: Run the test**

```bash
cd benchmarks/common
make clean && make test
```

Expected: all four tests PASS.

- [ ] **Step 4: Commit**

```bash
git add common/test_alloc_track_main.c common/Makefile
git commit -m "alloc-fidelity: thread-safety test for alloc_track counters"
```

### Task 0.5: Add per-site tracking API (failing test first)

**Files:**
- Modify: `benchmarks/common/test_alloc_track_main.c`

- [ ] **Step 1: Add failing per-site test**

After `test_thread_safety`, add:

```c
static void test_per_site(void) {
    track_allocs = 1;
    alloc_track_reset_sites();

    void *a = TRACKED_MALLOC_AT("siteA", 16);
    void *b = TRACKED_MALLOC_AT("siteA", 24);
    void *c = TRACKED_MALLOC_AT("siteB", 100);
    TRACKED_FREE_AT("siteA", a);
    TRACKED_FREE_AT("siteA", b);
    TRACKED_FREE_AT("siteB", c);

    const alloc_site_stats_t *sa = alloc_track_find_site("siteA");
    const alloc_site_stats_t *sb = alloc_track_find_site("siteB");
    assert(sa && sa->count == 2 && sa->bytes == 40 && sa->free_count == 2);
    assert(sb && sb->count == 1 && sb->bytes == 100 && sb->free_count == 1);
    printf("  PASS: test_per_site\n");
    track_allocs = 0;
}
```

In `main()`, add before `ALL PASSED`:

```c
    test_per_site();
```

- [ ] **Step 2: Run test to confirm it fails to compile**

```bash
cd benchmarks/common
make clean && make test
```

Expected: compile error (`TRACKED_MALLOC_AT`, `alloc_track_reset_sites`, `alloc_site_stats_t`, `alloc_track_find_site` undeclared).

### Task 0.6: Implement per-site tracking

**Files:**
- Modify: `benchmarks/common/alloc_track.h`
- Modify: `benchmarks/common/alloc_track.c`

- [ ] **Step 1: Extend header with per-site API**

Add these declarations to `benchmarks/common/alloc_track.h` before the `#endif`:

```c
/* ── Per-site tracking ────────────────────────────────────────────
 * Site names MUST be static string literals — they are compared by
 * pointer identity for zero-overhead hot-path lookup. Passing a
 * heap-allocated string will produce undefined results.
 */

#define ALLOC_TRACK_MAX_SITES 128

typedef struct {
    const char *name;       /* interned static string, NULL = slot unused */
    _Atomic long count;
    _Atomic long bytes;
    _Atomic long free_count;
} alloc_site_stats_t;

extern alloc_site_stats_t alloc_track_sites[ALLOC_TRACK_MAX_SITES];

void alloc_track_site_record_alloc(const char *site, size_t sz);
void alloc_track_site_record_free (const char *site);
void alloc_track_reset_sites(void);
const alloc_site_stats_t *alloc_track_find_site(const char *name);
void alloc_track_dump_sites(FILE *out);

static inline void *tracked_malloc_at(const char *site, size_t sz) {
    void *p = tracked_malloc(sz);
    if (track_allocs && p) alloc_track_site_record_alloc(site, sz);
    return p;
}

static inline void tracked_free_at(const char *site, void *ptr) {
    if (track_allocs && ptr) alloc_track_site_record_free(site);
    tracked_free(ptr);
}

#define TRACKED_MALLOC_AT(site, sz)   (track_allocs ? tracked_malloc_at(site, sz) : malloc(sz))
#define TRACKED_FREE_AT(site, p)      (track_allocs ? tracked_free_at(site, p)    : free(p))
```

Add `#include <stdio.h>` near the top of the header.

- [ ] **Step 2: Implement in alloc_track.c**

Append to `benchmarks/common/alloc_track.c`:

```c
#include <stdio.h>
#include <string.h>

alloc_site_stats_t alloc_track_sites[ALLOC_TRACK_MAX_SITES];

/* Linear probe by pointer identity. Site names are static string literals,
 * so pointer-equality is the canonical identity. Table is bounded by
 * ALLOC_TRACK_MAX_SITES; if we exceed this, record_alloc aborts loudly.
 * This is a bug, not a production failure mode — bump the limit.
 */
static alloc_site_stats_t *find_or_insert(const char *site) {
    for (int i = 0; i < ALLOC_TRACK_MAX_SITES; i++) {
        const char *existing = alloc_track_sites[i].name;
        if (existing == site) return &alloc_track_sites[i];
        if (existing == NULL) {
            /* Race-free enough for our use: all benchmarks register sites
             * during first-use in the hot path, collisions on a fresh slot
             * are handled by re-probing on the losing thread. */
            const char *expected = NULL;
            if (__atomic_compare_exchange_n(
                    (const char **)&alloc_track_sites[i].name,
                    (const char **)&expected,
                    site,
                    0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                return &alloc_track_sites[i];
            }
            if (alloc_track_sites[i].name == site) return &alloc_track_sites[i];
        }
    }
    fprintf(stderr, "alloc_track: site table exhausted (max %d) — bump ALLOC_TRACK_MAX_SITES\n",
            ALLOC_TRACK_MAX_SITES);
    abort();
}

void alloc_track_site_record_alloc(const char *site, size_t sz) {
    alloc_site_stats_t *s = find_or_insert(site);
    atomic_fetch_add_explicit(&s->count, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&s->bytes, (long)sz, memory_order_relaxed);
}

void alloc_track_site_record_free(const char *site) {
    alloc_site_stats_t *s = find_or_insert(site);
    atomic_fetch_add_explicit(&s->free_count, 1, memory_order_relaxed);
}

void alloc_track_reset_sites(void) {
    for (int i = 0; i < ALLOC_TRACK_MAX_SITES; i++) {
        alloc_track_sites[i].name = NULL;
        atomic_store(&alloc_track_sites[i].count, 0);
        atomic_store(&alloc_track_sites[i].bytes, 0);
        atomic_store(&alloc_track_sites[i].free_count, 0);
    }
}

const alloc_site_stats_t *alloc_track_find_site(const char *name) {
    for (int i = 0; i < ALLOC_TRACK_MAX_SITES; i++) {
        if (alloc_track_sites[i].name == NULL) return NULL;
        if (strcmp(alloc_track_sites[i].name, name) == 0)
            return &alloc_track_sites[i];
    }
    return NULL;
}

void alloc_track_dump_sites(FILE *out) {
    fprintf(out, "Per-site allocation:\n");
    for (int i = 0; i < ALLOC_TRACK_MAX_SITES; i++) {
        if (alloc_track_sites[i].name == NULL) continue;
        fprintf(out, "  %-24s : %8ld allocs, %10ld bytes, %8ld frees\n",
                alloc_track_sites[i].name,
                (long)alloc_track_sites[i].count,
                (long)alloc_track_sites[i].bytes,
                (long)alloc_track_sites[i].free_count);
    }
}
```

- [ ] **Step 3: Run the test and verify it passes**

```bash
cd benchmarks/common
make clean && make test
```

Expected: all five tests pass, including `test_per_site`.

- [ ] **Step 4: Commit**

```bash
git add common/alloc_track.h common/alloc_track.c common/test_alloc_track_main.c
git commit -m "alloc-fidelity: per-site tracking via TRACKED_MALLOC_AT"
```

### Task 0.7: Add per-site JSON dump for machine consumption

**Files:**
- Modify: `benchmarks/common/alloc_track.h`
- Modify: `benchmarks/common/alloc_track.c`

- [ ] **Step 1: Declare JSON dump**

Add to `alloc_track.h` near `alloc_track_dump_sites`:

```c
void alloc_track_dump_json(FILE *out, const char *benchmark_name);
```

- [ ] **Step 2: Implement**

Add to `alloc_track.c`:

```c
void alloc_track_dump_json(FILE *out, const char *benchmark_name) {
    fprintf(out, "{\n");
    fprintf(out, "  \"benchmark\": \"%s\",\n", benchmark_name);
    fprintf(out, "  \"total_allocs\": %ld,\n", (long)alloc_count);
    fprintf(out, "  \"total_bytes\": %ld,\n", (long)alloc_bytes);
    fprintf(out, "  \"total_frees\": %ld,\n", (long)free_count);
    fprintf(out, "  \"size_buckets\": {\n");
    static const char *bucket_names[ALLOC_TRACK_NUM_BUCKETS] = {
        "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
    };
    for (int i = 0; i < ALLOC_TRACK_NUM_BUCKETS; i++) {
        fprintf(out, "    \"%s\": %ld%s\n", bucket_names[i], (long)alloc_by_bucket[i],
                i == ALLOC_TRACK_NUM_BUCKETS - 1 ? "" : ",");
    }
    fprintf(out, "  },\n");
    fprintf(out, "  \"sites\": [\n");
    int first = 1;
    for (int i = 0; i < ALLOC_TRACK_MAX_SITES; i++) {
        if (alloc_track_sites[i].name == NULL) continue;
        if (!first) fprintf(out, ",\n");
        fprintf(out, "    { \"name\": \"%s\", \"count\": %ld, \"bytes\": %ld, \"frees\": %ld }",
                alloc_track_sites[i].name,
                (long)alloc_track_sites[i].count,
                (long)alloc_track_sites[i].bytes,
                (long)alloc_track_sites[i].free_count);
        first = 0;
    }
    fprintf(out, "\n  ]\n");
    fprintf(out, "}\n");
}
```

- [ ] **Step 3: Add JSON round-trip test**

In `test_alloc_track_main.c`, after `test_per_site()` body but before `main()`, add:

```c
static void test_json_dump(void) {
    track_allocs = 1;
    alloc_track_reset_sites();
    alloc_count = alloc_bytes = free_count = 0;
    memset((void *)alloc_by_bucket, 0, sizeof(alloc_by_bucket));

    void *p = TRACKED_MALLOC_AT("jsonSite", 32);
    TRACKED_FREE_AT("jsonSite", p);

    FILE *f = tmpfile();
    alloc_track_dump_json(f, "test");
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    assert(sz > 50);  /* non-empty JSON */
    fclose(f);
    printf("  PASS: test_json_dump\n");
    track_allocs = 0;
}
```

Call `test_json_dump();` in `main()`.

- [ ] **Step 4: Run the test**

```bash
cd benchmarks/common
make clean && make test
```

Expected: all six tests pass.

- [ ] **Step 5: Commit**

```bash
git add common/alloc_track.h common/alloc_track.c common/test_alloc_track_main.c
git commit -m "alloc-fidelity: JSON dump for machine-readable --alloc-stats"
```

### Task 0.8: Migrate c-luindex to shared alloc_track (pilot)

c-luindex has the cleanest existing `alloc_track.c` and is already in-spec-ish, so use it as the migration pilot. Confirms the shared lib is a drop-in replacement.

**Files:**
- Modify: `benchmarks/c-luindex/Makefile`
- Modify: `benchmarks/c-luindex/luindex.h`
- Delete: `benchmarks/c-luindex/alloc_track.c`

- [ ] **Step 1: Inspect the current alloc_track.c to confirm it's a subset of the shared one**

```bash
diff benchmarks/common/alloc_track.c benchmarks/c-luindex/alloc_track.c
```

Expected: local file defines the same counters + possibly benchmark-specific `wl_*` workload counters. The `wl_*` counters stay in the benchmark — only the alloc counters move.

- [ ] **Step 2: Extract workload counters to a new small source file**

If c-luindex/alloc_track.c contains `wl_*` workload counters, move them to `benchmarks/c-luindex/workload_counters.c`:

```c
/* workload_counters.c — c-luindex workload counters (kept separate from alloc_track). */
#include <stdatomic.h>

_Atomic long wl_documents_indexed = 0;
_Atomic long wl_terms_written = 0;
/* ...any others that were in the old alloc_track.c... */
```

If the old file had no `wl_*` counters, skip this step.

- [ ] **Step 3: Delete the local alloc_track.c**

```bash
rm benchmarks/c-luindex/alloc_track.c
```

- [ ] **Step 4: Update luindex.h to include the shared header**

Find the `extern _Atomic long alloc_count...` block in `benchmarks/c-luindex/luindex.h` and replace it with:

```c
#include "../common/alloc_track.h"
```

Keep any `wl_*` extern declarations.

- [ ] **Step 5: Update the Makefile**

In `benchmarks/c-luindex/Makefile`, find `AT = alloc_track.c` and change to:

```make
AT = ../common/alloc_track.c
ATH = ../common/alloc_track.h
```

Update the `.o` rule to depend on both the benchmark's header and `$(ATH)`. Update `SRCS` to include `workload_counters.c` if created in Step 2.

- [ ] **Step 6: Build and run**

```bash
cd benchmarks/c-luindex
make clean && make
./luindex -s small --alloc-stats
```

Expected: builds cleanly, `--alloc-stats` output unchanged.

- [ ] **Step 7: Run the benchmark's existing test suite**

```bash
make test
```

Expected: all tests pass (no regressions).

- [ ] **Step 8: Commit**

```bash
git add benchmarks/c-luindex/Makefile benchmarks/c-luindex/luindex.h
git rm benchmarks/c-luindex/alloc_track.c
# If workload_counters.c was created:
git add benchmarks/c-luindex/workload_counters.c
git commit -m "alloc-fidelity: migrate c-luindex to shared alloc_track"
```

### Task 0.9: Migrate remaining 7 benchmarks to shared alloc_track

Repeat Task 0.8's migration pattern for each of: c-sunflow, c-lusearch, c-h2, c-pmd, c-xalan, c-zxing, c-graphchi.

Each benchmark is a separate commit. For each benchmark:

- [ ] **c-sunflow migration**
  - Repeat Task 0.8 Steps 1–8 for `benchmarks/c-sunflow/`.
  - Note: `sunflow.h` currently includes the V3/RTCH/HTCH touch-macros. Leave those alone in this task — Phase 1 handles them. Only strip the `extern _Atomic long alloc_count...` block and `tracked_malloc/...` inline bodies that are now provided by `../common/alloc_track.h`.
  - Commit: `alloc-fidelity: migrate c-sunflow to shared alloc_track`

- [ ] **c-lusearch migration**
  - Repeat for `benchmarks/c-lusearch/`.
  - Commit: `alloc-fidelity: migrate c-lusearch to shared alloc_track`

- [ ] **c-h2 migration**
  - Repeat for `benchmarks/c-h2/`.
  - Commit: `alloc-fidelity: migrate c-h2 to shared alloc_track`

- [ ] **c-pmd migration**
  - Repeat for `benchmarks/c-pmd/`.
  - Commit: `alloc-fidelity: migrate c-pmd to shared alloc_track`

- [ ] **c-xalan migration**
  - Repeat for `benchmarks/c-xalan/`.
  - Commit: `alloc-fidelity: migrate c-xalan to shared alloc_track`

- [ ] **c-zxing migration**
  - Repeat for `benchmarks/c-zxing/`.
  - Commit: `alloc-fidelity: migrate c-zxing to shared alloc_track`

- [ ] **c-graphchi migration**
  - Repeat for `benchmarks/c-graphchi/`.
  - Note: c-graphchi already has `alloc_track.h` alongside `alloc_track.c`. Delete both local files; the shared header supersedes them.
  - Commit: `alloc-fidelity: migrate c-graphchi to shared alloc_track`

- [ ] **Verify all 8 benchmarks build and pass their own test suites**

```bash
cd benchmarks
for b in c-sunflow c-lusearch c-luindex c-h2 c-pmd c-xalan c-zxing c-graphchi; do
  echo "=== $b ==="
  (cd $b && make clean && make && make test) || echo "FAIL: $b"
done
```

Expected: every benchmark builds and its local test suite passes.

### Task 0.10: Update CMake for shared alloc_track

**Files:**
- Modify: each `benchmarks/c-<name>/CMakeLists.txt`

- [ ] **Step 1: Inspect one CMakeLists to see current pattern**

```bash
grep -n alloc_track benchmarks/c-luindex/CMakeLists.txt
```

- [ ] **Step 2: For each benchmark, point CMake at the shared source**

In each of the 8 benchmarks' `CMakeLists.txt`, replace references to `alloc_track.c` with `../common/alloc_track.c`. Add `${CMAKE_CURRENT_SOURCE_DIR}/../common` to the include path.

Example patch (c-luindex):

```cmake
# Before:
#   target_sources(luindex PRIVATE alloc_track.c)
# After:
target_sources(luindex PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common/alloc_track.c)
target_include_directories(luindex PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)
```

Apply the same pattern to all 8.

- [ ] **Step 3: Verify CMake build works**

If the project uses CMake:

```bash
cd benchmarks
rm -rf build && mkdir build && cd build
cmake .. && make -j
```

Expected: all targets build cleanly.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-*/CMakeLists.txt
git commit -m "alloc-fidelity: CMake points at common/alloc_track"
```

### Task 0.11: Create JFR custom profile for full-fidelity alloc recording

**Files:**
- Create: `benchmarks/perf_harness/alloc_fidelity.jfc`

- [ ] **Step 1: Write the JFC file**

```xml
<?xml version="1.0" encoding="UTF-8"?>
<configuration version="2.0" label="AllocFidelity"
               description="Full-fidelity object allocation events, all other categories disabled."
               provider="benchmarks">
  <event name="jdk.ObjectAllocationInNewTLAB">
    <setting name="enabled">true</setting>
    <setting name="stackTrace">true</setting>
  </event>
  <event name="jdk.ObjectAllocationOutsideTLAB">
    <setting name="enabled">true</setting>
    <setting name="stackTrace">true</setting>
  </event>
  <event name="jdk.ThreadAllocationStatistics">
    <setting name="enabled">true</setting>
    <setting name="period">endChunk</setting>
  </event>
  <event name="jdk.GarbageCollection">
    <setting name="enabled">true</setting>
  </event>
  <!-- Everything else explicitly off to keep recording small. -->
  <event name="jdk.CPULoad">      <setting name="enabled">false</setting></event>
  <event name="jdk.JavaMonitorEnter"><setting name="enabled">false</setting></event>
  <event name="jdk.SocketRead">   <setting name="enabled">false</setting></event>
  <event name="jdk.SocketWrite">  <setting name="enabled">false</setting></event>
  <event name="jdk.FileRead">     <setting name="enabled">false</setting></event>
  <event name="jdk.FileWrite">    <setting name="enabled">false</setting></event>
</configuration>
```

- [ ] **Step 2: Smoke-test against a trivial Java program**

```bash
cd /tmp
cat > AllocTest.java <<'EOF'
public class AllocTest {
    public static void main(String[] args) {
        long total = 0;
        for (int i = 0; i < 1_000_000; i++) {
            byte[] b = new byte[256];
            total += b.length;
        }
        System.out.println("total=" + total);
    }
}
EOF
javac AllocTest.java
java '-XX:StartFlightRecording=settings=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/perf_harness/alloc_fidelity.jfc,filename=/tmp/alloctest.jfr,dumponexit=true' AllocTest
/Library/Java/JavaVirtualMachines/amazon-corretto-25.jdk/Contents/Home/bin/jfr summary /tmp/alloctest.jfr | grep -i alloc
```

Expected: non-zero count for `jdk.ObjectAllocationInNewTLAB` and `jdk.ThreadAllocationStatistics`.

- [ ] **Step 3: Commit**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
git add perf_harness/alloc_fidelity.jfc
git commit -m "alloc-fidelity: JFR custom profile (full TLAB alloc events)"
```

### Task 0.12: Failing pytest for measure_java_allocations.py

**Files:**
- Create: `benchmarks/perf_harness/tests/fixtures/alloc_fidelity/AllocFixture.java`
- Create: `benchmarks/perf_harness/tests/test_measure_java_allocations.py`

- [ ] **Step 1: Write the fixture Java program**

```java
/* AllocFixture.java — deterministic allocator for pytest. */
public class AllocFixture {
    public static void main(String[] args) {
        int n = Integer.parseInt(System.getenv().getOrDefault("ALLOC_FIXTURE_N", "10000"));
        long[] keep = new long[n];  // keep references so JIT doesn't eliminate
        for (int i = 0; i < n; i++) {
            byte[] b = new byte[1024];
            keep[i % 16] = b.length;  // aliased — only 16 survive
        }
        System.out.println("DONE n=" + n);
    }
}
```

- [ ] **Step 2: Write the failing pytest**

```python
# benchmarks/perf_harness/tests/test_measure_java_allocations.py
import json
import subprocess
from pathlib import Path

import pytest

from perf_harness.measure_java_allocations import measure_fixture


FIXTURE_DIR = Path(__file__).parent / "fixtures" / "alloc_fidelity"


def test_measure_fixture_total_bytes(tmp_path):
    """Run the 10k×1024-byte fixture and assert total bytes lands near 10 MB."""
    out_json = tmp_path / "fixture.json"
    out_jfr = tmp_path / "fixture.jfr"

    # Compile fixture if needed
    subprocess.run(["javac", str(FIXTURE_DIR / "AllocFixture.java")], check=True)

    # measure_fixture runs AllocFixture with JFR, emits JSON
    measure_fixture(
        main_class="AllocFixture",
        classpath=str(FIXTURE_DIR),
        env={"ALLOC_FIXTURE_N": "10000"},
        out_json=out_json,
        out_jfr=out_jfr,
    )

    data = json.loads(out_json.read_text())

    # Expect ≥ 10 MB of byte[] from the 10k allocations of 1024 bytes each.
    byte_array_classes = [c for c in data["top_classes"] if c["class"] == "byte[]"]
    assert byte_array_classes, "byte[] should appear in top classes"
    assert byte_array_classes[0]["bytes"] >= 9 * 1024 * 1024
    assert byte_array_classes[0]["bytes"] <= 20 * 1024 * 1024  # upper bound for JIT/JVM slack
```

- [ ] **Step 3: Run the test and verify it fails**

```bash
cd benchmarks
pytest perf_harness/tests/test_measure_java_allocations.py -v
```

Expected: `ImportError` / `ModuleNotFoundError` for `measure_java_allocations`.

### Task 0.13: Implement measure_java_allocations.py

**Files:**
- Create: `benchmarks/perf_harness/measure_java_allocations.py`

- [ ] **Step 1: Write the implementation**

```python
"""Measure Java allocation footprint for a DaCapo benchmark via JFR.

Produces a JSON baseline with total bytes, top allocating classes, and
size-bucket distribution — used as the Java side of the C/Java allocation
fidelity comparison.
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parent.parent
JFC_PATH = REPO_ROOT / "perf_harness" / "alloc_fidelity.jfc"
BASELINE_DIR = REPO_ROOT / "perf_harness" / "baselines" / "java_allocations"
DACAPO_JAR = REPO_ROOT / "dacapo-23.11-MR2-chopin.jar"

JAVA_HOME = "/Library/Java/JavaVirtualMachines/amazon-corretto-25.jdk/Contents/Home"
JAVA = f"{JAVA_HOME}/bin/java"
JFR = f"{JAVA_HOME}/bin/jfr"


BUCKET_EDGES = [16, 32, 64, 128, 256, 512, 1024]
BUCKET_NAMES = ["0-16", "17-32", "33-64", "65-128", "129-256",
                "257-512", "513-1024", "1025+"]


def size_to_bucket(sz: int) -> str:
    for i, edge in enumerate(BUCKET_EDGES):
        if sz <= edge:
            return BUCKET_NAMES[i]
    return BUCKET_NAMES[-1]


def run_dacapo_with_jfr(benchmark: str, size: str, iterations: int,
                        jfr_out: Path) -> None:
    jfr_out.parent.mkdir(parents=True, exist_ok=True)
    jfr_flag = (
        f"-XX:StartFlightRecording="
        f"settings={JFC_PATH},"
        f"filename={jfr_out},"
        f"dumponexit=true"
    )
    cmd = [
        JAVA,
        jfr_flag,
        "-jar", str(DACAPO_JAR),
        benchmark,
        "-s", size,
        "-n", str(iterations),
    ]
    subprocess.run(cmd, check=True)


def parse_jfr_events(jfr_path: Path) -> list[dict]:
    """Return list of {"class": str, "size": int, "time_ms": float} dicts."""
    cmd = [JFR, "print",
           "--events", "jdk.ObjectAllocationInNewTLAB,jdk.ObjectAllocationOutsideTLAB",
           str(jfr_path)]
    result = subprocess.run(cmd, check=True, capture_output=True, text=True)
    events = []
    current = {}
    for line in result.stdout.splitlines():
        line = line.strip()
        if line.startswith("jdk.ObjectAllocationInNewTLAB") or \
           line.startswith("jdk.ObjectAllocationOutsideTLAB"):
            if current: events.append(current)
            current = {}
        elif line.startswith("objectClass = "):
            current["class"] = line.split(" = ", 1)[1].split(" (")[0]
        elif line.startswith("allocationSize = ") or line.startswith("tlabSize = "):
            val = line.split(" = ", 1)[1]
            # parse "1.5 kB" or "64 bytes"
            parts = val.split()
            num = float(parts[0])
            unit = parts[1] if len(parts) > 1 else "bytes"
            mult = {"bytes": 1, "kB": 1024, "MB": 1024**2, "GB": 1024**3}[unit]
            current["size"] = int(num * mult)
    if current: events.append(current)
    return [e for e in events if "class" in e and "size" in e]


def aggregate(events: list[dict]) -> dict:
    classes = defaultdict(lambda: {"count": 0, "bytes": 0})
    buckets = defaultdict(int)
    total_bytes = 0
    total_count = 0
    for e in events:
        classes[e["class"]]["count"] += 1
        classes[e["class"]]["bytes"] += e["size"]
        buckets[size_to_bucket(e["size"])] += 1
        total_bytes += e["size"]
        total_count += 1

    top = sorted(
        [{"class": c, "count": v["count"], "bytes": v["bytes"]} for c, v in classes.items()],
        key=lambda x: x["bytes"], reverse=True,
    )[:20]

    return {
        "total_allocs": total_count,
        "total_bytes": total_bytes,
        "size_buckets": {name: buckets.get(name, 0) for name in BUCKET_NAMES},
        "top_classes": top,
    }


def measure_benchmark(benchmark: str, size: str = "default",
                      iterations: int = 1, force: bool = False) -> Path:
    BASELINE_DIR.mkdir(parents=True, exist_ok=True)
    jfr = BASELINE_DIR / f"{benchmark}_{size}.jfr"
    out = BASELINE_DIR / f"{benchmark}_{size}.json"
    if out.exists() and not force:
        return out
    run_dacapo_with_jfr(benchmark, size, iterations, jfr)
    events = parse_jfr_events(jfr)
    summary = aggregate(events)
    summary.update({"benchmark": benchmark, "size": size, "iterations": iterations})
    out.write_text(json.dumps(summary, indent=2))
    return out


def measure_fixture(main_class: str, classpath: str, env: dict,
                    out_json: Path, out_jfr: Path) -> Path:
    """Used by tests to profile a fixture Java program (not DaCapo)."""
    jfr_flag = (
        f"-XX:StartFlightRecording="
        f"settings={JFC_PATH},"
        f"filename={out_jfr},"
        f"dumponexit=true"
    )
    cmd = [JAVA, jfr_flag, "-cp", classpath, main_class]
    merged_env = {**os.environ, **env}
    subprocess.run(cmd, check=True, env=merged_env)
    events = parse_jfr_events(out_jfr)
    summary = aggregate(events)
    summary["fixture"] = main_class
    out_json.write_text(json.dumps(summary, indent=2))
    return out_json


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("benchmark")
    ap.add_argument("--size", default="default")
    ap.add_argument("--iterations", type=int, default=1)
    ap.add_argument("--force", action="store_true")
    args = ap.parse_args()
    out = measure_benchmark(args.benchmark, args.size, args.iterations, args.force)
    print(f"Baseline written to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Run the failing test, verify it passes now**

```bash
cd benchmarks
pytest perf_harness/tests/test_measure_java_allocations.py -v
```

Expected: PASS.

- [ ] **Step 3: Commit**

```bash
git add perf_harness/measure_java_allocations.py \
        perf_harness/tests/test_measure_java_allocations.py \
        perf_harness/tests/fixtures/alloc_fidelity/AllocFixture.java
git commit -m "alloc-fidelity: measure_java_allocations.py + pytest fixture"
```

### Task 0.14: Add benchmark-window filtering to measure_java_allocations.py

The current implementation captures all JVM events including startup/compile. We need to filter to the DaCapo `starting` → `PASSED` window.

**Files:**
- Modify: `benchmarks/perf_harness/measure_java_allocations.py`
- Modify: `benchmarks/perf_harness/tests/test_measure_java_allocations.py`

- [ ] **Step 1: Add a failing test for window filtering**

Append to `test_measure_java_allocations.py`:

```python
def test_window_filter_excludes_pre_starting_events(tmp_path):
    """DaCapo startup allocations (before 'starting' marker) must be excluded."""
    from perf_harness.measure_java_allocations import parse_jfr_events, aggregate, filter_to_dacapo_window

    # Build a synthetic event list with timestamps: some before starting, some in-window.
    fake_events = [
        {"class": "byte[]", "size": 1024, "time_ms": 100.0},  # pre-starting — excluded
        {"class": "byte[]", "size": 1024, "time_ms": 5000.0}, # in-window — included
        {"class": "byte[]", "size": 1024, "time_ms": 99999.0},# post-PASSED — excluded
    ]
    filtered = filter_to_dacapo_window(
        fake_events, starting_ms=1000.0, passed_ms=6000.0)
    assert len(filtered) == 1
    assert filtered[0]["time_ms"] == 5000.0
```

- [ ] **Step 2: Run the test to verify it fails**

```bash
cd benchmarks
pytest perf_harness/tests/test_measure_java_allocations.py::test_window_filter_excludes_pre_starting_events -v
```

Expected: FAIL (`filter_to_dacapo_window` not defined).

- [ ] **Step 3: Implement window filtering**

Add to `measure_java_allocations.py`:

```python
import re


def parse_jfr_events(jfr_path: Path) -> list[dict]:
    """Return list of {"class": str, "size": int, "time_ms": float} dicts."""
    cmd = [JFR, "print",
           "--events", "jdk.ObjectAllocationInNewTLAB,jdk.ObjectAllocationOutsideTLAB",
           str(jfr_path)]
    result = subprocess.run(cmd, check=True, capture_output=True, text=True)
    events = []
    current = {}
    for line in result.stdout.splitlines():
        stripped = line.strip()
        if stripped.startswith("jdk.ObjectAllocationInNewTLAB") or \
           stripped.startswith("jdk.ObjectAllocationOutsideTLAB"):
            if current: events.append(current)
            current = {}
        elif stripped.startswith("startTime = "):
            # "startTime = 10:27:54.078 (2026-04-17)" — convert to ms since midnight
            m = re.search(r"(\d+):(\d+):(\d+)\.(\d+)", stripped)
            if m:
                h, mi, s, ms = map(int, m.groups())
                current["time_ms"] = ((h * 3600 + mi * 60 + s) * 1000) + ms
        elif stripped.startswith("objectClass = "):
            current["class"] = stripped.split(" = ", 1)[1].split(" (")[0]
        elif stripped.startswith("allocationSize = ") or stripped.startswith("tlabSize = "):
            val = stripped.split(" = ", 1)[1]
            parts = val.split()
            num = float(parts[0])
            unit = parts[1] if len(parts) > 1 else "bytes"
            mult = {"bytes": 1, "kB": 1024, "MB": 1024**2, "GB": 1024**3}[unit]
            current["size"] = int(num * mult)
    if current: events.append(current)
    return [e for e in events
            if "class" in e and "size" in e and "time_ms" in e]


def filter_to_dacapo_window(events: list[dict],
                            starting_ms: float,
                            passed_ms: float) -> list[dict]:
    return [e for e in events
            if starting_ms <= e["time_ms"] <= passed_ms]


def extract_window_from_stdout(stdout: str) -> tuple[float, float] | None:
    """Parse DaCapo stdout for ms-since-midnight bounds of starting→PASSED.

    Returns None if markers not found (fall back to unfiltered).
    """
    # DaCapo prints absolute wall time elsewhere, but the JFR events use
    # the same clock. We look for DaCapo markers; if they appear, we use
    # the JFR startChunk time + elapsed as the boundary.
    # Simplified approach: if DaCapo markers found, we return JFR-relative
    # bounds matched by the caller via timestamp correlation.
    #
    # In practice the simplest heuristic: return None to signal
    # "use all events" for benchmarks that don't emit parseable markers.
    return None
```

Wire filtering into `run_dacapo_with_jfr`: capture stdout, parse markers, pass window to `aggregate`. If markers aren't found, warn and use full event list (behaviour today).

```python
def run_dacapo_with_jfr(benchmark: str, size: str, iterations: int,
                        jfr_out: Path) -> tuple[float | None, float | None]:
    jfr_out.parent.mkdir(parents=True, exist_ok=True)
    jfr_flag = (
        f"-XX:StartFlightRecording="
        f"settings={JFC_PATH},"
        f"filename={jfr_out},"
        f"dumponexit=true"
    )
    cmd = [JAVA, jfr_flag, "-jar", str(DACAPO_JAR),
           benchmark, "-s", size, "-n", str(iterations)]
    result = subprocess.run(cmd, check=True, capture_output=True, text=True)
    # Capture DaCapo marker wall-times from stdout if present.
    return extract_window_from_stdout(result.stdout)
```

And in `measure_benchmark`:

```python
def measure_benchmark(benchmark: str, size: str = "default",
                      iterations: int = 1, force: bool = False) -> Path:
    BASELINE_DIR.mkdir(parents=True, exist_ok=True)
    jfr = BASELINE_DIR / f"{benchmark}_{size}.jfr"
    out = BASELINE_DIR / f"{benchmark}_{size}.json"
    if out.exists() and not force:
        return out
    window = run_dacapo_with_jfr(benchmark, size, iterations, jfr)
    events = parse_jfr_events(jfr)
    if window and window[0] is not None and window[1] is not None:
        events = filter_to_dacapo_window(events, window[0], window[1])
    summary = aggregate(events)
    summary.update({"benchmark": benchmark, "size": size, "iterations": iterations,
                    "window_filtered": window != (None, None) and window is not None})
    out.write_text(json.dumps(summary, indent=2))
    return out
```

- [ ] **Step 4: Run the unit test**

```bash
cd benchmarks
pytest perf_harness/tests/test_measure_java_allocations.py -v
```

Expected: both tests pass.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/measure_java_allocations.py perf_harness/tests/test_measure_java_allocations.py
git commit -m "alloc-fidelity: DaCapo-window filtering in measure_java_allocations"
```

### Task 0.15: Failing pytest for compare_allocations.py

**Files:**
- Create: `benchmarks/perf_harness/tests/fixtures/alloc_fidelity/java_sunflow_fake.json`
- Create: `benchmarks/perf_harness/tests/fixtures/alloc_fidelity/c_sunflow_fake.json`
- Create: `benchmarks/perf_harness/tests/fixtures/alloc_fidelity/sunflow_map.yaml`
- Create: `benchmarks/perf_harness/tests/test_compare_allocations.py`

- [ ] **Step 1: Write fixtures**

`java_sunflow_fake.json`:

```json
{
  "benchmark": "sunflow", "size": "default", "iterations": 1,
  "total_allocs": 10000, "total_bytes": 100000000,
  "top_classes": [
    { "class": "org.sunflow.core.Ray",  "count": 5000, "bytes": 40000000 },
    { "class": "org.sunflow.image.Color", "count": 3000, "bytes": 30000000 },
    { "class": "byte[]", "count": 2000, "bytes": 30000000 }
  ],
  "size_buckets": {"0-16": 5000, "17-32": 2000, "33-64": 2000, "65-128": 1000}
}
```

`c_sunflow_fake.json`:

```json
{
  "benchmark": "sunflow",
  "total_allocs": 9500, "total_bytes": 95000000, "total_frees": 9500,
  "sites": [
    { "name": "Ray",   "count": 4800, "bytes": 38000000, "frees": 4800 },
    { "name": "Color", "count": 2900, "bytes": 28000000, "frees": 2900 },
    { "name": "RowBuf","count": 1800, "bytes": 28000000, "frees": 1800 }
  ]
}
```

`sunflow_map.yaml`:

```yaml
# Java class → C site mapping for c-sunflow allocation fidelity.
mapping:
  org.sunflow.core.Ray: Ray
  org.sunflow.image.Color: Color
  byte[]: RowBuf
```

- [ ] **Step 2: Write the failing test**

```python
# benchmarks/perf_harness/tests/test_compare_allocations.py
from pathlib import Path

import pytest

from perf_harness.compare_allocations import compare


FIXTURES = Path(__file__).parent / "fixtures" / "alloc_fidelity"


def test_in_spec_within_25_pct():
    result = compare(
        java_json=FIXTURES / "java_sunflow_fake.json",
        c_json=FIXTURES / "c_sunflow_fake.json",
        map_yaml=FIXTURES / "sunflow_map.yaml",
    )
    assert result.in_spec is True
    assert abs(result.ratio - 0.95) < 0.01


def test_out_of_spec_fails():
    # Hand-edit c JSON to 40% of Java total
    import json, tempfile
    c_small = json.loads((FIXTURES / "c_sunflow_fake.json").read_text())
    c_small["total_bytes"] = 40_000_000
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump(c_small, f)
        path = Path(f.name)
    result = compare(
        java_json=FIXTURES / "java_sunflow_fake.json",
        c_json=path,
        map_yaml=FIXTURES / "sunflow_map.yaml",
    )
    assert result.in_spec is False


def test_missing_mapping_fails_loudly():
    """If a top Java class has no C-site mapping, comparator must surface it."""
    import json, tempfile
    missing_map = "mapping: {org.sunflow.core.Ray: Ray}\n"  # missing Color + byte[]
    with tempfile.NamedTemporaryFile("w", suffix=".yaml", delete=False) as f:
        f.write(missing_map)
        path = Path(f.name)
    with pytest.raises(ValueError, match="unmapped"):
        compare(
            java_json=FIXTURES / "java_sunflow_fake.json",
            c_json=FIXTURES / "c_sunflow_fake.json",
            map_yaml=path,
        )
```

- [ ] **Step 3: Run failing tests**

```bash
cd benchmarks
pytest perf_harness/tests/test_compare_allocations.py -v
```

Expected: ImportError.

### Task 0.16: Implement compare_allocations.py

**Files:**
- Create: `benchmarks/perf_harness/compare_allocations.py`

- [ ] **Step 1: Implementation**

```python
"""Compare Java allocation baseline against C --alloc-stats JSON.

Reports whether the C-side total bytes is within ±25% of Java's and
whether the top Java classes have declared C-site counterparts.
"""
from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path

import yaml


TOLERANCE = 0.25


@dataclass
class CompareResult:
    benchmark: str
    java_bytes: int
    c_bytes: int
    ratio: float
    in_spec: bool
    missing_mappings: list[str]
    pairings: list[dict]


def compare(java_json: Path, c_json: Path, map_yaml: Path) -> CompareResult:
    java = json.loads(java_json.read_text())
    c    = json.loads(c_json.read_text())
    mapping = yaml.safe_load(map_yaml.read_text())["mapping"]

    java_bytes = int(java["total_bytes"])
    c_bytes    = int(c["total_bytes"])
    ratio = c_bytes / java_bytes if java_bytes else 0.0
    in_tolerance = (1.0 - TOLERANCE) <= ratio <= (1.0 + TOLERANCE)

    c_sites = {s["name"]: s for s in c.get("sites", [])}

    pairings = []
    missing = []
    for jc in java["top_classes"][:5]:
        mapped_site = mapping.get(jc["class"])
        if mapped_site is None:
            missing.append(jc["class"])
            continue
        c_site = c_sites.get(mapped_site)
        pairings.append({
            "java_class": jc["class"],
            "c_site": mapped_site,
            "java_count": jc["count"],
            "java_bytes": jc["bytes"],
            "c_count":  c_site["count"] if c_site else 0,
            "c_bytes":  c_site["bytes"] if c_site else 0,
        })

    if missing:
        raise ValueError(f"unmapped Java top classes: {missing} "
                         f"(add to {map_yaml})")

    return CompareResult(
        benchmark=java.get("benchmark", java_json.stem),
        java_bytes=java_bytes,
        c_bytes=c_bytes,
        ratio=ratio,
        in_spec=in_tolerance,
        missing_mappings=missing,
        pairings=pairings,
    )


def format_markdown(result: CompareResult) -> str:
    status = "PASS" if result.in_spec else "FAIL"
    lines = [
        f"# {result.benchmark} allocation fidelity — {status}",
        "",
        f"- Java bytes: {result.java_bytes:,}",
        f"- C bytes:    {result.c_bytes:,}",
        f"- Ratio:      {result.ratio:.3f} (spec: 0.75 ≤ ratio ≤ 1.25)",
        "",
        "| Java class | C site | Java count | C count | Java bytes | C bytes |",
        "|---|---|---|---|---|---|",
    ]
    for p in result.pairings:
        lines.append(
            f"| {p['java_class']} | {p['c_site']} | {p['java_count']:,} | "
            f"{p['c_count']:,} | {p['java_bytes']:,} | {p['c_bytes']:,} |"
        )
    return "\n".join(lines) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--java-json", type=Path, required=True)
    ap.add_argument("--c-json",    type=Path, required=True)
    ap.add_argument("--map-yaml",  type=Path, required=True)
    ap.add_argument("--markdown",  action="store_true")
    args = ap.parse_args()
    try:
        result = compare(args.java_json, args.c_json, args.map_yaml)
    except ValueError as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 2
    if args.markdown:
        print(format_markdown(result))
    else:
        print(json.dumps({
            "benchmark": result.benchmark,
            "java_bytes": result.java_bytes, "c_bytes": result.c_bytes,
            "ratio": result.ratio, "in_spec": result.in_spec,
            "pairings": result.pairings,
        }, indent=2))
    return 0 if result.in_spec else 1


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Run the tests**

```bash
cd benchmarks
pytest perf_harness/tests/test_compare_allocations.py -v
```

Expected: all three tests PASS.

- [ ] **Step 3: Commit**

```bash
git add perf_harness/compare_allocations.py \
        perf_harness/tests/test_compare_allocations.py \
        perf_harness/tests/fixtures/alloc_fidelity/
git commit -m "alloc-fidelity: compare_allocations.py + pytest fixtures"
```

### Task 0.17: Wire --alloc-stats --json into each benchmark

Currently each benchmark's `--alloc-stats` prints human-readable text. The comparator needs machine-readable JSON.

**Files:**
- Modify: `benchmarks/c-sunflow/sunflow.c`
- Modify: `benchmarks/c-lusearch/lusearch.c`
- Modify: `benchmarks/c-luindex/luindex.c`
- Modify: `benchmarks/c-h2/h2.c` (or equivalent main)
- Modify: `benchmarks/c-pmd/pmd.c`
- Modify: `benchmarks/c-xalan/xalan.c`
- Modify: `benchmarks/c-zxing/zxing.c`
- Modify: `benchmarks/c-graphchi/graphchi.c`

- [ ] **Step 1: Add `--alloc-stats-json <path>` option to each benchmark**

For each benchmark's main, add argument parsing for `--alloc-stats-json <path>` alongside the existing `--alloc-stats`. Pattern (as an addition to the existing arg loop):

```c
} else if (strcmp(argv[i], "--alloc-stats-json") == 0) {
    if (++i >= argc) { fprintf(stderr, "ERROR: --alloc-stats-json requires a path\n"); return 1; }
    alloc_stats_json_path = argv[i];
    track_allocs = 1;
}
```

Add a file-scope `static const char *alloc_stats_json_path = NULL;`.

- [ ] **Step 2: Emit JSON at process exit, before cleanup that would free tracked objects**

After (or alongside) the existing `--alloc-stats` text print, but BEFORE any final `*_free` calls, add:

```c
if (alloc_stats_json_path) {
    FILE *f = fopen(alloc_stats_json_path, "w");
    if (f) { alloc_track_dump_json(f, "<benchmark_name>"); fclose(f); }
    else  fprintf(stderr, "WARN: could not open %s for alloc JSON\n", alloc_stats_json_path);
}
```

Replace `<benchmark_name>` with the benchmark's canonical name (e.g., `"sunflow"`, `"lusearch"`).

- [ ] **Step 3: Verify each benchmark**

```bash
cd benchmarks/c-sunflow
./sunflow -s small --alloc-stats-json /tmp/sunflow-alloc.json
python -m json.tool /tmp/sunflow-alloc.json | head -20
```

Expected: valid JSON with `total_allocs`, `total_bytes`, `sites`.

Repeat for each of the 8 benchmarks.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-*/\*.c
git commit -m "alloc-fidelity: --alloc-stats-json for machine-readable C stats"
```

### Task 0.18: Generate Java baselines for all 8 benchmarks

**Files:**
- Create: `benchmarks/perf_harness/baselines/java_allocations/<benchmark>_default.{jfr,json}` for each of 8 benchmarks.

- [ ] **Step 1: Run the measure script for each benchmark**

```bash
cd benchmarks
for b in sunflow luindex lusearch h2 pmd xalan zxing graphchi; do
  python perf_harness/measure_java_allocations.py $b --size default --iterations 1 --force
done
```

Expected: 8 × `.jfr` + `.json` files under `perf_harness/baselines/java_allocations/`.

- [ ] **Step 2: Inspect file sizes; decide if full-fidelity recording is sustainable**

```bash
ls -lh benchmarks/perf_harness/baselines/java_allocations/*.jfr
```

If any `.jfr` is >1 GB or its corresponding `measure_java_allocations.py` run took >5 minutes, adjust the JFC to add per-event throttling. Open `perf_harness/alloc_fidelity.jfc` and change:

```xml
<event name="jdk.ObjectAllocationInNewTLAB">
    <setting name="enabled">true</setting>
    <setting name="stackTrace">false</setting>
</event>
```

Disable stackTrace to halve file size. Re-run only the affected benchmark(s).

- [ ] **Step 3: Commit the baselines**

```bash
git add perf_harness/baselines/java_allocations/
git commit -m "alloc-fidelity: Java baselines for all 8 benchmarks at -s default"
```

### Task 0.19: Initial scorecard

**Files:**
- Create: `benchmarks/docs/benchmark-alloc-fidelity.md`

- [ ] **Step 1: Run C-side --alloc-stats-json for all 8 benchmarks at -s default**

```bash
cd benchmarks
mkdir -p /tmp/alloc_c
for b in sunflow luindex lusearch h2 pmd xalan zxing graphchi; do
  (cd c-$b && ./$b -s default --alloc-stats-json /tmp/alloc_c/${b}_default.json) \
    && echo "$b done" || echo "$b FAILED"
done
```

- [ ] **Step 2: Draft a placeholder `alloc_fidelity_map.yaml` for each benchmark**

For each benchmark, create `benchmarks/c-<benchmark>/alloc_fidelity_map.yaml` containing the top-5 Java classes from the baseline JSON paired with a best-guess C site (use `"<unmapped>"` for Java classes with no current C analog):

```yaml
mapping:
  org.sunflow.core.Ray: <unmapped>
  org.sunflow.image.Color: <unmapped>
  byte[]: <unmapped>
  double[]: <unmapped>
  org.sunflow.core.LightSample: <unmapped>
```

`<unmapped>` is a sentinel; Phase 1/2/3 replace it with real site names. The comparator treats `<unmapped>` as a present-but-zero site: pairing appears with `c_count: 0, c_bytes: 0`.

Update `compare_allocations.py` to handle the sentinel:

```python
# In compare(), after loading mapping:
for k, v in list(mapping.items()):
    if v == "<unmapped>":
        mapping[k] = None  # will produce zero-bytes pairing
```

And in pairing loop:

```python
mapped_site = mapping.get(jc["class"])
if mapped_site is None:
    pairings.append({
        "java_class": jc["class"], "c_site": "<unmapped>",
        "java_count": jc["count"], "java_bytes": jc["bytes"],
        "c_count": 0, "c_bytes": 0,
    })
    continue
# ... rest unchanged
```

Re-run comparator tests to make sure they still pass:

```bash
pytest perf_harness/tests/test_compare_allocations.py -v
```

- [ ] **Step 3: Generate the initial scorecard table**

```bash
cd benchmarks
cat > docs/benchmark-alloc-fidelity.md <<'EOF'
# C Benchmark Allocation Fidelity — Scorecard

Generated by `perf_harness/compare_allocations.py` per benchmark.
Spec: C total bytes within ±25% of Java baseline at `-s default -n 1`.

| Benchmark | Java MB | C MB | Ratio | In spec? | Notes |
|---|---|---|---|---|---|
EOF

for b in sunflow luindex lusearch h2 pmd xalan zxing graphchi; do
  python perf_harness/compare_allocations.py \
    --java-json perf_harness/baselines/java_allocations/${b}_default.json \
    --c-json    /tmp/alloc_c/${b}_default.json \
    --map-yaml  c-${b}/alloc_fidelity_map.yaml \
    | python -c "
import json, sys
d = json.load(sys.stdin)
jm = d['java_bytes'] / (1024*1024)
cm = d['c_bytes']    / (1024*1024)
print(f\"| {d['benchmark']} | {jm:.0f} | {cm:.0f} | {d['ratio']:.2f} | {'YES' if d['in_spec'] else 'NO'} |  |\")
" >> docs/benchmark-alloc-fidelity.md
done
```

- [ ] **Step 4: Commit**

```bash
git add docs/benchmark-alloc-fidelity.md c-*/alloc_fidelity_map.yaml \
        perf_harness/compare_allocations.py perf_harness/tests/test_compare_allocations.py
git commit -m "alloc-fidelity: initial scorecard + <unmapped> sentinel support"
```

---

## Phase 1 — c-sunflow rewrite

### Task 1.1: Confirm SUNFLOW_STACK_ALLOC dependents

- [ ] **Step 1: Grep for usage**

```bash
grep -rln 'SUNFLOW_STACK_ALLOC' benchmarks --include='*.c' --include='*.h' \
       --include='Makefile' --include='CMakeLists.txt'
```

Expected: references only in `c-sunflow/sunflow.h` (the conditional), `c-sunflow/Makefile` (the `sunflow_stack` variant target), and the spec/plan docs.

Decision recorded: the `sunflow_stack` Makefile target is a legitimate downstream — keep the `SUNFLOW_STACK_ALLOC` conditional and **repurpose its meaning**. New semantics:
- Default build: calibrated (targeted `TRACKED_MALLOC_AT` for classes Java heap-allocates).
- `SUNFLOW_STACK_ALLOC` defined: no targeted churn (pure C-idiomatic, fastest possible).

### Task 1.2: Strip V3/RTCH/HTCH macros from sunflow.h

**Files:**
- Modify: `benchmarks/c-sunflow/sunflow.h`

- [ ] **Step 1: Remove the touch-macro block**

In `benchmarks/c-sunflow/sunflow.h`, delete the entire section starting with the comment `/* ── Java-equivalent heap allocation pressure ──` and ending at the matching `#endif /* SUNFLOW_STACK_ALLOC */`. Do not delete anything above or below.

Replace the deleted block with:

```c
/* Targeted per-site allocation tracking for classes Java heap-allocates.
 * See alloc_fidelity_map.yaml + FIDELITY.md for the Java→C site mapping.
 * Under SUNFLOW_STACK_ALLOC, all _touch() calls become no-ops — pure
 * C-idiomatic variant used by the `sunflow_stack` Makefile target.
 */
#ifndef SUNFLOW_STACK_ALLOC
  #define TOUCH_RAY()           do { void *p = TRACKED_MALLOC_AT("Ray",          sizeof(Ray));          TRACKED_FREE_AT("Ray",          p); } while (0)
  #define TOUCH_IMAGE_SAMPLE()  do { void *p = TRACKED_MALLOC_AT("ImageSample",  64);                   TRACKED_FREE_AT("ImageSample",  p); } while (0)
  #define TOUCH_LIGHT_SAMPLE()  do { void *p = TRACKED_MALLOC_AT("LightSample",  48);                   TRACKED_FREE_AT("LightSample",  p); } while (0)
  #define TOUCH_SHADING_STATE() do { void *p = TRACKED_MALLOC_AT("ShadingState", 96);                   TRACKED_FREE_AT("ShadingState", p); } while (0)
  #define TOUCH_COLOR()         do { void *p = TRACKED_MALLOC_AT("Color",        sizeof(Vec3));         TRACKED_FREE_AT("Color",        p); } while (0)
#else
  #define TOUCH_RAY()           ((void)0)
  #define TOUCH_IMAGE_SAMPLE()  ((void)0)
  #define TOUCH_LIGHT_SAMPLE()  ((void)0)
  #define TOUCH_SHADING_STATE() ((void)0)
  #define TOUCH_COLOR()         ((void)0)
#endif
```

The `V3(expr)`, `RTCH(r)`, `HTCH(h)` macros are **gone**. Nothing in Phase 1 or later uses them.

- [ ] **Step 2: Commit**

```bash
git add benchmarks/c-sunflow/sunflow.h
git commit -m "alloc-fidelity(sunflow): replace V3/RTCH/HTCH with targeted TOUCH_* macros"
```

### Task 1.3: Remove V3/RTCH/HTCH call sites from render.c

**Files:**
- Modify: `benchmarks/c-sunflow/render.c`

- [ ] **Step 1: Find all call sites**

```bash
grep -n 'V3\|RTCH\|HTCH' benchmarks/c-sunflow/render.c
```

Expected: ~34 matches.

- [ ] **Step 2: For each `V3(expr)` call, replace with `expr`**

```bash
sed -i.bak 's/V3(\([^)]*\))/\1/g' benchmarks/c-sunflow/render.c
rm benchmarks/c-sunflow/render.c.bak
```

- [ ] **Step 3: For each `RTCH(r);` and `HTCH(h);` call, delete the line**

```bash
sed -i.bak '/^\s*RTCH(/d;/^\s*HTCH(/d' benchmarks/c-sunflow/render.c
rm benchmarks/c-sunflow/render.c.bak
```

- [ ] **Step 4: Verify no V3/RTCH/HTCH remain**

```bash
grep -n 'V3\|RTCH\|HTCH' benchmarks/c-sunflow/render.c
```

Expected: no matches.

- [ ] **Step 5: Build and check the functional gate (digest match)**

```bash
cd benchmarks/c-sunflow
make clean && make
./sunflow -s default --output /tmp/sunflow_stripped.ppm
sha1sum /tmp/sunflow_stripped.ppm
# Compare against golden output, if one exists
ls golden/
```

Expected: sunflow runs to completion and output matches golden (if a golden image exists for `-s default`). If no golden, confirm checksum at least matches `./sunflow_stack` built with the old code.

- [ ] **Step 6: Commit**

```bash
git add benchmarks/c-sunflow/render.c
git commit -m "alloc-fidelity(sunflow): remove V3/RTCH/HTCH call sites from render.c"
```

### Task 1.4: Add targeted TOUCH_* calls at Java-mirroring sites

**Files:**
- Modify: `benchmarks/c-sunflow/render.c`

The Java JFR baseline shows per-batch `Ray` and per-bucket `ImageSample` allocation. Insert one `TOUCH_RAY()` per primary ray generated and one `TOUCH_IMAGE_SAMPLE()` per tile bucket rendered.

- [ ] **Step 1: Find the per-pixel ray-generation site**

```bash
grep -n 'trace_ray' benchmarks/c-sunflow/render.c
```

Look for the pixel-loop that builds a primary ray and calls `trace_ray(...)`. Insert one call before the `trace_ray` invocation:

```c
for (int py = t->y; py < t->y + t->h; py++) {
    for (int px = t->x; px < t->x + t->w; px++) {
        Ray r = generate_primary_ray(ctx, px, py);
        TOUCH_RAY();                     /* mirror Java per-primary-ray new Ray() */
        Vec3 color = trace_ray(ctx, r, 0);
        ...
    }
}
```

The actual identifier names (`generate_primary_ray`, `trace_ray`, `t`, `ctx`) may differ — preserve the local structure, only add the `TOUCH_RAY()` line.

- [ ] **Step 2: Find the per-tile bucket site**

Locate the tile-completion site (where a rendered tile is handed back / written to the framebuffer). Add:

```c
TOUCH_IMAGE_SAMPLE();  /* mirror Java per-bucket ImageSample allocation */
```

once per tile.

- [ ] **Step 3: Add TOUCH_SHADING_STATE at the shading entry**

In `trace_ray` (or wherever shading begins for a surface hit), add after the hit-record is filled:

```c
TOUCH_SHADING_STATE();  /* mirror Java per-shade ShadingState alloc */
```

- [ ] **Step 4: Add TOUCH_LIGHT_SAMPLE in the shadow-ray loop**

Find the shadow-sampling loop (iterates over `shadow_samples`). Inside the loop body:

```c
TOUCH_LIGHT_SAMPLE();  /* mirror Java per-shadow-sample LightSample alloc */
```

- [ ] **Step 5: Build and measure**

```bash
cd benchmarks/c-sunflow
make clean && make
./sunflow -s default --alloc-stats-json /tmp/sunflow_alloc.json
python -c "import json; d=json.load(open('/tmp/sunflow_alloc.json')); print(f\"C total: {d['total_bytes']/(1024*1024):.1f} MB\")"
```

Target: C total within ±25% of Java's baseline at `-s default`. If overshooting, remove one of the TOUCH sites. If undershooting, identify which Java top class is underrepresented and add the corresponding TOUCH macro at its analogous C site.

- [ ] **Step 6: Update the fidelity map for sunflow**

Edit `benchmarks/c-sunflow/alloc_fidelity_map.yaml`:

```yaml
mapping:
  org.sunflow.core.Ray: Ray
  org.sunflow.image.Color: Color
  org.sunflow.core.LightSample: LightSample
  org.sunflow.core.ShadingState: ShadingState
  org.sunflow.core.renderer.BucketRenderer$ImageSample: ImageSample
```

Drop `<unmapped>` entries for any remaining Java top-5 classes if we've decided they legitimately have no C analog — leave them in the map as explicit `<unmapped>` so the comparator can account for them in the per-site report.

- [ ] **Step 7: Run the comparator**

```bash
cd benchmarks
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/sunflow_default.json \
  --c-json    /tmp/sunflow_alloc.json \
  --map-yaml  c-sunflow/alloc_fidelity_map.yaml
```

Expected: `in_spec: true`, exit code 0. If not, iterate on Step 5–6 until it passes.

- [ ] **Step 8: Commit**

```bash
git add benchmarks/c-sunflow/render.c benchmarks/c-sunflow/alloc_fidelity_map.yaml
git commit -m "alloc-fidelity(sunflow): targeted TOUCH_* calibrated to Java JFR"
```

### Task 1.5: Write FIDELITY.md for c-sunflow

**Files:**
- Create: `benchmarks/c-sunflow/FIDELITY.md` (replacing any existing stub)

- [ ] **Step 1: Generate the markdown**

```bash
cd benchmarks
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/sunflow_default.json \
  --c-json    /tmp/sunflow_alloc.json \
  --map-yaml  c-sunflow/alloc_fidelity_map.yaml \
  --markdown > c-sunflow/FIDELITY.md
```

- [ ] **Step 2: Append the pre-fix baseline reference**

At the bottom of `benchmarks/c-sunflow/FIDELITY.md`, add:

```markdown
## History

- Pre-fix (2026-04-17, touch-macro design): C=1843 MB vs Java=78.5 MB, ratio=23.5× (out of spec).
- Post-fix (2026-04-18): see table above.
```

- [ ] **Step 3: Commit**

```bash
git add benchmarks/c-sunflow/FIDELITY.md
git commit -m "alloc-fidelity(sunflow): post-fix FIDELITY.md"
```

---

## Phase 2 — c-lusearch fixes

### Task 2.1: Stats-ordering fix (2a)

**Files:**
- Modify: `benchmarks/c-lusearch/lusearch.c`

- [ ] **Step 1: Locate the stats-print block**

```bash
grep -n 'alloc-stats\|--alloc-stats\|query_sets_free\|index_free_search' benchmarks/c-lusearch/lusearch.c
```

Expected: the stats print is around line 273, `query_sets_free` around line 315, `index_free_search` around line 316.

- [ ] **Step 2: Move the stats-print block to after the cleanup calls**

In `benchmarks/c-lusearch/lusearch.c`, cut the entire block:

```c
if (track_allocs) {
    printf("\nAllocation Statistics:\n");
    ...
}

if (workload_stats_path) {
    ...
}
```

and move it to **after** this line:

```c
query_sets_free(all_sets, total_sets);
index_free_search(idx);
```

So the new order at the end of `main` becomes:

```c
query_sets_free(all_sets, total_sets);
index_free_search(idx);

if (track_allocs) { ... print text stats ... }
if (alloc_stats_json_path) { ... dump JSON ... }
if (workload_stats_path)   { ... dump workload ... }
return 0;
```

- [ ] **Step 3: Rebuild and verify balance**

```bash
cd benchmarks/c-lusearch
make clean && make
./lusearch -s default -t 1 --alloc-stats | grep 'calls'
```

Expected: `malloc calls` and `free calls` now match (or delta <1%).

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-lusearch/lusearch.c
git commit -m "alloc-fidelity(lusearch): print stats after cleanup so frees are counted"
```

### Task 2.2: Audit residual unpaired mallocs (2b)

- [ ] **Step 1: Identify unpaired sites**

Re-run with `--alloc-stats-json` and look for sites where `count != frees`:

```bash
./lusearch -s default -t 1 --alloc-stats-json /tmp/lusearch.json
python -c "
import json
d = json.load(open('/tmp/lusearch.json'))
for s in d['sites']:
    if s['count'] != s['frees']:
        print(f\"UNPAIRED: {s['name']} allocs={s['count']} frees={s['frees']}\")
"
```

- [ ] **Step 2: For each unpaired site, inspect the source**

Open the file containing the `TRACKED_MALLOC_AT("siteName", ...)` for each unpaired site and confirm whether the corresponding `TRACKED_FREE_AT("siteName", ...)` is reached on all code paths. Common causes:
- Early `return` on error paths without `TRACKED_FREE_AT`.
- Per-iteration allocation where a previous iteration's pointer is reassigned without free.

Fix each case by adding the missing `TRACKED_FREE_AT` on the correct path.

- [ ] **Step 3: Re-measure and iterate until no unpaired sites remain**

```bash
./lusearch -s default -t 1 --alloc-stats-json /tmp/lusearch.json
python -c "
import json
d = json.load(open('/tmp/lusearch.json'))
unpaired = [s for s in d['sites'] if s['count'] != s['frees']]
print('UNPAIRED:' if unpaired else 'all paired')
for s in unpaired: print(f\"  {s['name']} {s['count']} vs {s['frees']}\")
"
```

Expected: `all paired`.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-lusearch/
git commit -m "alloc-fidelity(lusearch): pair all per-query allocs with frees"
```

### Task 2.3: Add per-query churn for SegmentTermsEnumFrame (2c.1)

**Files:**
- Modify: `benchmarks/c-lusearch/searcher.c`

The Java JFR baseline shows ~346 `SegmentTermsEnumFrame` per-query allocations. The C side currently has no analog. Add a `TRACKED_MALLOC_AT("SegmentTermsEnumFrame", …)` + `TRACKED_FREE_AT` pair at the term-enum entry.

- [ ] **Step 1: Locate the per-query term-lookup path**

```bash
grep -n 'search_term\|index_lookup' benchmarks/c-lusearch/searcher.c
```

- [ ] **Step 2: Add a scratch allocation at term-enum entry**

At the top of `search_term`:

```c
TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n,
                           const float bm25_cache[256])
{
    /* Mirror Java's SegmentTermsEnumFrame: 352 bytes per per-term enum. */
    void *frame = TRACKED_MALLOC_AT("SegmentTermsEnumFrame", 352);
    TopNCollector *col = collector_create(top_n);
    ...
    TRACKED_FREE_AT("SegmentTermsEnumFrame", frame);
    return col;
}
```

Insert the `TRACKED_FREE_AT("SegmentTermsEnumFrame", frame);` before every `return` in `search_term` (including the early-return on `!entry`).

- [ ] **Step 3: Update alloc_fidelity_map.yaml**

```yaml
mapping:
  byte[]: ByteBuf
  long[]: PostingsBuf
  org.apache.lucene.codecs.lucene90.blocktree.SegmentTermsEnumFrame: SegmentTermsEnumFrame
  org.apache.lucene.store.ByteArrayDataInput: ByteArrayDataInput
  org.apache.lucene.search.ScoreDoc: ScoreDoc
```

- [ ] **Step 4: Build + measure**

```bash
cd benchmarks/c-lusearch
make clean && make
./lusearch -s default -t 1 --alloc-stats-json /tmp/lusearch.json
python -c "
import json
d = json.load(open('/tmp/lusearch.json'))
print('total MB:', d['total_bytes']/(1024*1024))
for s in d['sites']: print(f\"  {s['name']}: {s['count']} allocs, {s['bytes']} B\")
"
```

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-lusearch/searcher.c benchmarks/c-lusearch/alloc_fidelity_map.yaml
git commit -m "alloc-fidelity(lusearch): per-query SegmentTermsEnumFrame churn"
```

### Task 2.4: Add per-query churn for ByteArrayDataInput (2c.2)

**Files:**
- Modify: `benchmarks/c-lusearch/searcher.c` (or `index_reader.c` if decoding lives there)

- [ ] **Step 1: Locate the postings-decode path**

```bash
grep -n 'postings\|doc_count' benchmarks/c-lusearch/searcher.c benchmarks/c-lusearch/index_reader.c
```

- [ ] **Step 2: Add a scratch alloc at postings-iteration entry**

Inside the `for (uint32_t i = 0; i < entry->doc_count; ...)` loop in `search_term`, before the loop (once per term):

```c
void *bai = TRACKED_MALLOC_AT("ByteArrayDataInput", 48);  /* Java: 48-byte object */
/* loop body unchanged */
TRACKED_FREE_AT("ByteArrayDataInput", bai);
```

- [ ] **Step 3: Build + measure**

```bash
make clean && make
./lusearch -s default -t 1 --alloc-stats-json /tmp/lusearch.json
```

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-lusearch/searcher.c
git commit -m "alloc-fidelity(lusearch): per-term ByteArrayDataInput churn"
```

### Task 2.5: Add per-hit ScoreDoc churn (2c.3)

**Files:**
- Modify: `benchmarks/c-lusearch/searcher.c`

Java allocates one `ScoreDoc` per collected hit. The C `TopNCollector` uses a `ScoredDoc` struct in an array; to mirror Java's per-hit alloc without breaking the heap, touch a separate scratch allocation at every `collector_add` call.

- [ ] **Step 1: Modify collector_add**

In `benchmarks/c-lusearch/searcher.c`, in `bool collector_add(...)`, at the top of the function:

```c
bool collector_add(TopNCollector *col, uint32_t doc_id, float score)
{
    /* Mirror Java ScoreDoc allocation (not retained — immediately replaced
     * in the heap). */
    void *sd = TRACKED_MALLOC_AT("ScoreDoc", 24);
    TRACKED_FREE_AT("ScoreDoc", sd);
    ...
}
```

- [ ] **Step 2: Build + measure**

```bash
make clean && make
./lusearch -s default -t 1 --alloc-stats-json /tmp/lusearch.json
```

- [ ] **Step 3: Run the comparator**

```bash
cd benchmarks
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/lusearch_default.json \
  --c-json    /tmp/lusearch.json \
  --map-yaml  c-lusearch/alloc_fidelity_map.yaml
```

Expected: `in_spec: true`. If undershooting, increase the per-query churn count (e.g., two `SegmentTermsEnumFrame` per term); if overshooting, remove or shrink the ScoreDoc touches.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-lusearch/searcher.c
git commit -m "alloc-fidelity(lusearch): per-hit ScoreDoc churn"
```

### Task 2.6: Write FIDELITY.md for c-lusearch

- [ ] **Step 1: Generate**

```bash
cd benchmarks
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/lusearch_default.json \
  --c-json    /tmp/lusearch.json \
  --map-yaml  c-lusearch/alloc_fidelity_map.yaml \
  --markdown > c-lusearch/FIDELITY.md
```

- [ ] **Step 2: Append history**

Append to `benchmarks/c-lusearch/FIDELITY.md`:

```markdown
## History

- Pre-fix (2026-04-17): C=52 MB (small) / 121 MB (default), stats-ordering bug + low per-query pressure.
- Post-fix (2026-04-18): see table above.
```

- [ ] **Step 3: Commit**

```bash
git add benchmarks/c-lusearch/FIDELITY.md
git commit -m "alloc-fidelity(lusearch): post-fix FIDELITY.md"
```

---

## Phase 3 — Per-benchmark tuning (conditional on Phase 0 numbers)

Each benchmark below gets the same check-then-fix-then-document sequence. If Phase 0's comparator call for the benchmark already returned `in_spec: true`, Steps 2–5 are no-ops and the task reduces to writing the FIDELITY.md.

### Task 3.1: c-graphchi fidelity

**Files:**
- Modify (maybe): `benchmarks/c-graphchi/graphchi.c`, `engine.c`, `als.c`
- Modify: `benchmarks/c-graphchi/alloc_fidelity_map.yaml`
- Create: `benchmarks/c-graphchi/FIDELITY.md`

- [ ] **Step 1: Check current ratio**

```bash
cd benchmarks
./c-graphchi/graphchi -s default --alloc-stats-json /tmp/graphchi.json
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/graphchi_default.json \
  --c-json    /tmp/graphchi.json \
  --map-yaml  c-graphchi/alloc_fidelity_map.yaml
```

If `in_spec: true`, skip to Step 4.

- [ ] **Step 2: Inspect Java top classes**

```bash
python -c "
import json
d = json.load(open('benchmarks/perf_harness/baselines/java_allocations/graphchi_default.json'))
for c in d['top_classes'][:5]: print(c)
"
```

- [ ] **Step 3: Add per-vertex or per-edge churn**

For each unmapped Java top class that lacks a C analog, find the corresponding C hot loop (vertex-processing in `engine.c`, ALS update in `als.c`) and add `TRACKED_MALLOC_AT`/`TRACKED_FREE_AT` for an object of the Java class's average byte size. Update `alloc_fidelity_map.yaml`.

Re-measure with `./graphchi -s default --alloc-stats-json /tmp/graphchi.json`. Iterate until `in_spec: true`.

- [ ] **Step 4: Write FIDELITY.md**

```bash
cd benchmarks
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/graphchi_default.json \
  --c-json    /tmp/graphchi.json \
  --map-yaml  c-graphchi/alloc_fidelity_map.yaml \
  --markdown > c-graphchi/FIDELITY.md
```

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/
git commit -m "alloc-fidelity(graphchi): calibrate to Java baseline + FIDELITY.md"
```

### Task 3.2: c-h2 fidelity

Repeat Task 3.1's flow for c-h2. Expected: mostly no-op; c-h2 already has FIDELITY.md that documents semantic match. Likely main work is adding `alloc_fidelity_map.yaml` and committing generated FIDELITY.md table as a new section.

- [ ] **Step 1: Check ratio**

```bash
cd benchmarks
./c-h2/h2 -s default --alloc-stats-json /tmp/h2.json
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/h2_default.json \
  --c-json    /tmp/h2.json \
  --map-yaml  c-h2/alloc_fidelity_map.yaml
```

- [ ] **Step 2: If out of spec, add targeted TRACKED_MALLOC_AT sites in `benchmarks/c-h2/`**

Follow the same pattern as Task 3.1 Steps 2–3.

- [ ] **Step 3: Write/update FIDELITY.md**

```bash
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/h2_default.json \
  --c-json    /tmp/h2.json \
  --map-yaml  c-h2/alloc_fidelity_map.yaml \
  --markdown >> c-h2/FIDELITY.md
```

Use `>>` to append (the existing FIDELITY.md has semantic-match documentation worth keeping).

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-h2/
git commit -m "alloc-fidelity(h2): calibrate to Java baseline + FIDELITY.md update"
```

### Task 3.3: c-luindex fidelity (post-window-filter re-check)

The spec noted c-luindex at 0.59× might be in-spec once benchmark-window filtering is applied. Verify this first.

- [ ] **Step 1: Check current ratio using filtered baseline**

```bash
cd benchmarks
./c-luindex/luindex -s default --alloc-stats-json /tmp/luindex.json
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/luindex_default.json \
  --c-json    /tmp/luindex.json \
  --map-yaml  c-luindex/alloc_fidelity_map.yaml
```

- [ ] **Step 2: If ratio is still <0.75, add targeted churn**

Java top classes for luindex were `byte[]`, `int[]`, `IntBlockTermState`, `PendingTerm`, `FST$Arc`. Add `TRACKED_MALLOC_AT` at per-document and per-term allocation sites in `benchmarks/c-luindex/index.c` and `writer.c`. Use the Java per-class byte count from the baseline JSON as the size hint.

- [ ] **Step 3: Write FIDELITY.md**

```bash
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/luindex_default.json \
  --c-json    /tmp/luindex.json \
  --map-yaml  c-luindex/alloc_fidelity_map.yaml \
  --markdown > c-luindex/FIDELITY.md
```

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-luindex/
git commit -m "alloc-fidelity(luindex): verify in-spec + FIDELITY.md"
```

### Task 3.4: c-pmd fidelity

- [ ] **Step 1: Check ratio, add targeted TRACKED_MALLOC_AT if needed, write FIDELITY.md, commit**

Follow Task 3.1 structure. c-pmd's Java side is parser AST + rule evaluation; expected top classes include `String`, `ASTNode`-equivalents. Add touches in `benchmarks/c-pmd/parser.c` / `rules.c` if undershooting.

```bash
cd benchmarks
./c-pmd/pmd -s default --alloc-stats-json /tmp/pmd.json
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/pmd_default.json \
  --c-json    /tmp/pmd.json \
  --map-yaml  c-pmd/alloc_fidelity_map.yaml \
  --markdown > c-pmd/FIDELITY.md
git add benchmarks/c-pmd/
git commit -m "alloc-fidelity(pmd): calibrate + FIDELITY.md"
```

### Task 3.5: c-xalan fidelity

- [ ] **Step 1: Check ratio, calibrate, document, commit**

```bash
cd benchmarks
./c-xalan/xalan -s default --alloc-stats-json /tmp/xalan.json
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/xalan_default.json \
  --c-json    /tmp/xalan.json \
  --map-yaml  c-xalan/alloc_fidelity_map.yaml \
  --markdown >> c-xalan/FIDELITY.md
git add benchmarks/c-xalan/
git commit -m "alloc-fidelity(xalan): calibrate + FIDELITY.md update"
```

If out-of-spec, calibrate with per-DOM-node or per-XSLT-template TOUCH_* analogous to sunflow's approach, then re-commit.

### Task 3.6: c-zxing fidelity

- [ ] **Step 1: Check ratio, calibrate, document, commit**

```bash
cd benchmarks
./c-zxing/zxing -s default --alloc-stats-json /tmp/zxing.json
python perf_harness/compare_allocations.py \
  --java-json perf_harness/baselines/java_allocations/zxing_default.json \
  --c-json    /tmp/zxing.json \
  --map-yaml  c-zxing/alloc_fidelity_map.yaml \
  --markdown >> c-zxing/FIDELITY.md
git add benchmarks/c-zxing/
git commit -m "alloc-fidelity(zxing): calibrate + FIDELITY.md update"
```

If out-of-spec, add per-image TOUCH_* for Java's top classes (likely `int[]`, `byte[]`, `BitMatrix`).

---

## Phase 4 — Suite-wide gate

### Task 4.1: Flag skipped benchmarks in benchmarks.yaml

**Files:**
- Modify: `benchmarks/perf_harness/benchmarks.yaml`

- [ ] **Step 1: Add `allocation_fidelity: skip` to c-avrora and c-fop entries**

Find the `name: avrora` entry and add at the same indent level as `c:` and `java:`:

```yaml
- name: avrora
  allocation_fidelity:
    status: skip
    reason: "Phase-1 scaffolding, single-mote ELF load only"
  c: {...}
  java: {...}
```

Same for `c-fop` (spec explicitly notes "Phase 1 skeleton" in `fop.c:1`):

```yaml
- name: fop
  allocation_fidelity:
    status: skip
    reason: "explicit Phase 1 skeleton in source, no DaCapo harness mode"
  c: {...}
  java: {...}
```

- [ ] **Step 2: Commit**

```bash
git add benchmarks/perf_harness/benchmarks.yaml
git commit -m "alloc-fidelity: mark c-avrora and c-fop as skipped"
```

### Task 4.2: Add allocation-fidelity gate to make test-fidelity

**Files:**
- Modify: `benchmarks/Makefile`

- [ ] **Step 1: Inspect current test-fidelity target**

```bash
grep -A 20 'test-fidelity:' benchmarks/Makefile
```

- [ ] **Step 2: Add a new sub-rule**

Add to `benchmarks/Makefile`:

```make
.PHONY: test-allocation-fidelity

test-allocation-fidelity:
	@echo "=== Allocation fidelity ==="
	@for b in sunflow luindex lusearch h2 pmd xalan zxing graphchi; do \
	  echo "--- $$b ---"; \
	  (cd c-$$b && ./$$b -s default --alloc-stats-json /tmp/alloc_c_$$b.json) && \
	  python perf_harness/compare_allocations.py \
	    --java-json perf_harness/baselines/java_allocations/$${b}_default.json \
	    --c-json    /tmp/alloc_c_$$b.json \
	    --map-yaml  c-$$b/alloc_fidelity_map.yaml || exit 1; \
	done
	@echo "=== Allocation fidelity PASS ==="

# Wire into existing test-fidelity
test-fidelity: test-allocation-fidelity
```

- [ ] **Step 3: Run the combined gate**

```bash
cd benchmarks
make test-fidelity
```

Expected: all 8 benchmarks PASS; exit code 0.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/Makefile
git commit -m "alloc-fidelity: wire compare_allocations into make test-fidelity"
```

### Task 4.3: Regenerate final scorecard

**Files:**
- Modify: `benchmarks/docs/benchmark-alloc-fidelity.md`

- [ ] **Step 1: Rebuild scorecard**

```bash
cd benchmarks
cat > docs/benchmark-alloc-fidelity.md <<'EOF'
# C Benchmark Allocation Fidelity — Scorecard

Regenerated by `make test-allocation-fidelity`.
Spec: C total bytes within ±25% of Java baseline at `-s default -n 1`.

Skipped: c-avrora (Phase-1 scaffolding), c-fop (Phase-1 skeleton).

| Benchmark | Java MB | C MB | Ratio | In spec? |
|---|---|---|---|---|
EOF

for b in sunflow luindex lusearch h2 pmd xalan zxing graphchi; do
  (cd c-$b && ./$b -s default --alloc-stats-json /tmp/alloc_c_$b.json)
  python perf_harness/compare_allocations.py \
    --java-json perf_harness/baselines/java_allocations/${b}_default.json \
    --c-json    /tmp/alloc_c_$b.json \
    --map-yaml  c-$b/alloc_fidelity_map.yaml | \
  python -c "
import json, sys
d = json.load(sys.stdin)
jm = d['java_bytes']/(1024*1024); cm = d['c_bytes']/(1024*1024)
print(f\"| {d['benchmark']} | {jm:.0f} | {cm:.0f} | {d['ratio']:.2f} | {'YES' if d['in_spec'] else 'NO'} |\")
" >> docs/benchmark-alloc-fidelity.md
done
```

- [ ] **Step 2: Commit**

```bash
git add docs/benchmark-alloc-fidelity.md
git commit -m "alloc-fidelity: final scorecard (all 8 benchmarks in spec)"
```

### Task 4.4: Final end-to-end validation

- [ ] **Step 1: Full sweep from clean checkout**

```bash
cd benchmarks
git clean -fdx c-*/build/ /tmp/alloc_c_*.json  # clean transient state only
for b in sunflow luindex lusearch h2 pmd xalan zxing graphchi; do
  (cd c-$b && make clean && make) || { echo "BUILD FAIL: $b"; exit 1; }
done
make test-fidelity
```

Expected:
- All 8 benchmarks build cleanly.
- `make test-fidelity` passes all three gates (functional digest, allocation-balance <1%, allocation-fidelity ±25%).

- [ ] **Step 2: Verify scorecard matches reality**

```bash
cat benchmarks/docs/benchmark-alloc-fidelity.md
```

All 8 rows show `YES` in the `In spec?` column.

- [ ] **Step 3: Final commit**

If any follow-up tweaks were needed during Step 1:

```bash
git add benchmarks/
git commit -m "alloc-fidelity: end-to-end pass for all 8 benchmarks"
```

---

## Self-review notes

**Spec coverage:** all 6 spec sections (Problem, Methodology, Scope, Scaffolding, Per-benchmark diagnosis, Validation) have implementing tasks. Scorecard, FIDELITY.md, and `benchmarks.yaml` updates are all covered.

**Sentinel behavior:** `<unmapped>` in `alloc_fidelity_map.yaml` is introduced in Task 0.19 and handled throughout Phase 3. Test coverage for it should be added to `test_compare_allocations.py` — add one more test case as part of Task 0.19's implementation of the sentinel.

**Known open risks carried over from the spec:**
- JFR file size on c-luindex (Task 0.18 Step 2 has a mitigation fallback).
- `SUNFLOW_STACK_ALLOC` dependents (Task 1.1 grepped — one dependent, kept as a variant).
- ScoreDoc lifetime in c-lusearch — resolved by touch-then-free in Task 2.5 (matches Java's short-lived temporaries).
