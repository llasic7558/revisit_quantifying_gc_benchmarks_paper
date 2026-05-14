# c-lusearch Implementation Plan

> **For agentic workers:** REQUIRED: Use superpowers:subagent-driven-development (if subagents available) or superpowers:executing-plans to implement this plan. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** C implementation of DaCapo lusearch — loads a c-luindex binary index, runs BM25-scored term queries from DaCapo query files, writes ranked results per thread.

**Architecture:** Single binary that loads a pre-built inverted index (from c-luindex), parses query files (one term per line, 256 per file), spawns N pthreads that each search their slice of query sets using BM25 scoring with top-N min-heap collection, and writes per-thread output files. No modifications to c-luindex — doc lengths are derived from posting data at load time.

**Tech Stack:** C11, pthreads, POSIX (getline, clock_gettime). Same allocator variant pattern as c-luindex (glibc/mimalloc/jemalloc/tcmalloc).

**Spec:** `docs/superpowers/specs/2026-03-17-c-lusearch-design.md`

---

## File Structure

```
benchmarks/c-lusearch/
├── Makefile              # Build system (mirrors c-luindex pattern)
├── lusearch.h            # Data structures, prototypes, alloc tracking macros
├── lusearch.c            # Main: CLI parsing, thread spawning, timing, reporting
├── index_reader.c        # Load c-luindex binary index, compute doc lengths
├── searcher.c            # BM25 scoring, top-N min-heap, per-term search
├── query.c               # Parse DaCapo query files (one term per line)
├── alloc_track.c         # Allocation tracking globals (copy from c-luindex)
├── benchmark.sh          # C vs Java lusearch head-to-head comparison
├── test_query_main.c     # Unit tests for query parsing
├── test_index_reader_main.c  # Unit tests for index loading
├── test_searcher_main.c  # Unit tests for BM25 + top-N
└── data/                 # Symlinked query files from DaCapo
```

**Responsibilities:**
- `lusearch.h` — All shared types (`SearchIndex`, `TermEntry`, `Posting`, `ScoredDoc`, `TopNCollector`, `QuerySet`, `ThreadCtx`) + allocation tracking macros (identical to luindex.h pattern)
- `index_reader.c` — Reads c-luindex's binary format: `[u32 num_terms][u32 num_docs]` then per term `[u16 term_len][bytes][u32 post_count][u32 doc_id, u32 tf]*`. Builds sorted `TermEntry[]` for binary search. Computes `doc_lengths[]` by summing `term_freq` across all postings per doc.
- `searcher.c` — `search_term()` does binary search for term, scores all postings with BM25, collects top-N via min-heap. Pure functions, no global state.
- `query.c` — Reads a directory of `queryNNNN.txt` files, returns array of `QuerySet` structs.
- `lusearch.c` — CLI, size presets, spawns pthreads, each thread calls `search_term()` for its query slice, writes `lusearch.outN`.
- `alloc_track.c` — Identical copy from `c-luindex/alloc_track.c`.

---

## Chunk 1: Foundation (scaffold + query parser + index reader)

### Task 1: Scaffold directory and header

**Files:**
- Create: `benchmarks/c-lusearch/lusearch.h`
- Create: `benchmarks/c-lusearch/alloc_track.c`
- Create: `benchmarks/c-lusearch/Makefile`

- [ ] **Step 1: Create c-lusearch directory**

```bash
mkdir -p benchmarks/c-lusearch
```

- [ ] **Step 2: Copy alloc_track.c from c-luindex**

```bash
cp benchmarks/c-luindex/alloc_track.c benchmarks/c-lusearch/alloc_track.c
```

- [ ] **Step 3: Write lusearch.h**

```c
#ifndef LUSEARCH_H
#define LUSEARCH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ── Data Structures ─────────────────────────────────────────────── */

typedef struct {
    uint32_t doc_id;
    uint32_t term_freq;
} Posting;

typedef struct {
    char     *term;
    uint32_t  doc_count;
    Posting  *postings;
} TermEntry;

typedef struct {
    TermEntry *terms;           /* sorted by term (binary search) */
    uint32_t   num_terms;
    uint32_t   num_docs;
    float     *doc_lengths;     /* token count per doc (for BM25) */
    float      avg_doc_length;
} SearchIndex;

typedef struct {
    uint32_t doc_id;
    float    score;
} ScoredDoc;

typedef struct {
    ScoredDoc *hits;            /* min-heap */
    int        count;
    int        capacity;        /* top-N */
} TopNCollector;

typedef struct {
    char **terms;
    int    count;
} QuerySet;

typedef struct {
    const SearchIndex *index;
    QuerySet          *query_sets;
    int                num_sets;
    int                thread_id;
    const char        *output_dir;
    int                top_n;
} ThreadCtx;

/* ── Function Prototypes ─────────────────────────────────────────── */

/* index_reader.c */
SearchIndex *index_load(const char *index_dir);
void         index_free_search(SearchIndex *idx);
TermEntry   *index_lookup(const SearchIndex *idx, const char *term);

/* searcher.c */
TopNCollector *collector_create(int capacity);
void           collector_free(TopNCollector *col);
void           collector_add(TopNCollector *col, uint32_t doc_id, float score);
float          bm25_score(uint32_t tf, uint32_t df, uint32_t num_docs,
                          float dl, float avgdl);
TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n);

/* query.c */
QuerySet *query_load_file(const char *path);
void      query_set_free(QuerySet *qs);
QuerySet *query_load_sets(const char *query_dir, int max_sets, int *out_count);
void      query_sets_free(QuerySet *sets, int count);

/* ── Allocation tracking (same pattern as c-luindex) ─────────────── */
/* NOTE: counters are not atomic. --alloc-stats is only accurate with -t 1.
   With multiple threads the counts will have races but this is acceptable
   for approximate stats — the search results are unaffected. */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[];
int size_to_bucket(size_t sz);

static inline void *tracked_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline void *tracked_calloc(size_t n, size_t sz)
{
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)(n * sz);
        alloc_by_bucket[size_to_bucket(n * sz)]++;
    }
    return p;
}

static inline void *tracked_realloc(void *ptr, size_t sz)
{
    void *p = realloc(ptr, sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline char *tracked_strdup(const char *s)
{
    char *p = strdup(s);
    if (track_allocs && p) {
        size_t sz = strlen(s) + 1;
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline void tracked_free(void *ptr)
{
    if (track_allocs && ptr)
        free_count++;
    free(ptr);
}

#define TRACKED_MALLOC(sz)       (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)    (track_allocs ? tracked_calloc(n, sz) : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)   (track_allocs ? tracked_realloc(p, sz) : realloc(p, sz))
#define TRACKED_STRDUP(s)        (track_allocs ? tracked_strdup(s) : strdup(s))
#define TRACKED_FREE(p)          (track_allocs ? tracked_free(p) : free(p))

#endif /* LUSEARCH_H */
```

- [ ] **Step 4: Write initial Makefile**

```makefile
CC ?= gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lpthread -lm

SRCS = lusearch.c index_reader.c searcher.c query.c alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = lusearch

AT = alloc_track.c

TESTS = test_query_main test_index_reader_main test_searcher_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += lusearch_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += lusearch_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += lusearch_jemalloc
endif

.PHONY: all clean test allocator-variants setup-data

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c lusearch.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Test targets
test_query_main: test_query_main.c query.c $(AT) lusearch.h
	$(CC) $(CFLAGS) -o $@ test_query_main.c query.c $(AT) $(LDFLAGS)

test_index_reader_main: test_index_reader_main.c index_reader.c $(AT) lusearch.h
	$(CC) $(CFLAGS) -o $@ test_index_reader_main.c index_reader.c $(AT) $(LDFLAGS)

test_searcher_main: test_searcher_main.c searcher.c index_reader.c $(AT) lusearch.h
	$(CC) $(CFLAGS) -o $@ test_searcher_main.c searcher.c index_reader.c $(AT) $(LDFLAGS)

test: $(TESTS)
	@echo "=== Running tests ==="
	@fail=0; \
	for t in $(TESTS); do \
		echo "--- $$t ---"; \
		./$$t || fail=1; \
	done; \
	if [ $$fail -eq 0 ]; then echo "=== ALL TESTS PASSED ==="; \
	else echo "=== SOME TESTS FAILED ==="; exit 1; fi

DACAPO_DATA = ../dacapo-23.11-MR2-chopin/dat/lusearch
LUINDEX_DIR = ../c-luindex

setup-data:
	@mkdir -p data/queries
	@if [ -d "$(DACAPO_DATA)/queries" ]; then \
		cp $(DACAPO_DATA)/queries/query*.txt data/queries/; \
		echo "Copied query files to data/queries/"; \
	else \
		echo "ERROR: DaCapo query files not found at $(DACAPO_DATA)/queries"; \
		exit 1; \
	fi

# Allocator variant binaries
lusearch_tcmalloc: $(SRCS) lusearch.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal) $(LDFLAGS)

lusearch_mimalloc: $(SRCS) lusearch.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

lusearch_jemalloc: $(SRCS) lusearch.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

clean:
	rm -f $(OBJS) $(TARGET) $(TESTS) lusearch_tcmalloc lusearch_mimalloc lusearch_jemalloc
```

- [ ] **Step 5: Commit scaffold**

```bash
git add benchmarks/c-lusearch/lusearch.h benchmarks/c-lusearch/alloc_track.c benchmarks/c-lusearch/Makefile
git commit -m "feat(c-lusearch): scaffold directory, header, and Makefile"
```

---

### Task 2: Query file parser

**Files:**
- Create: `benchmarks/c-lusearch/test_query_main.c`
- Create: `benchmarks/c-lusearch/query.c`

- [ ] **Step 1: Write test_query_main.c**

```c
#include "lusearch.h"
#include <assert.h>

static int tests_passed = 0;

/* Helper: write a temp query file */
static void write_query_file(const char *path, const char *content)
{
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(content, f);
    fclose(f);
}

static void test_load_single_file(void)
{
    write_query_file("/tmp/test_query.txt", "hello\nworld\nfoo\n");
    QuerySet *qs = query_load_file("/tmp/test_query.txt");
    assert(qs != NULL);
    assert(qs->count == 3);
    assert(strcmp(qs->terms[0], "hello") == 0);
    assert(strcmp(qs->terms[1], "world") == 0);
    assert(strcmp(qs->terms[2], "foo") == 0);
    query_set_free(qs);
    printf("  PASS: test_load_single_file\n");
    tests_passed++;
}

static void test_empty_file(void)
{
    write_query_file("/tmp/test_query_empty.txt", "");
    QuerySet *qs = query_load_file("/tmp/test_query_empty.txt");
    assert(qs != NULL);
    assert(qs->count == 0);
    query_set_free(qs);
    printf("  PASS: test_empty_file\n");
    tests_passed++;
}

static void test_trailing_newline(void)
{
    write_query_file("/tmp/test_query_trail.txt", "alpha\nbeta\n");
    QuerySet *qs = query_load_file("/tmp/test_query_trail.txt");
    assert(qs != NULL);
    assert(qs->count == 2);
    assert(strcmp(qs->terms[0], "alpha") == 0);
    assert(strcmp(qs->terms[1], "beta") == 0);
    query_set_free(qs);
    printf("  PASS: test_trailing_newline\n");
    tests_passed++;
}

static void test_load_directory(void)
{
    /* Create temp dir with 2 query files */
    system("mkdir -p /tmp/test_queries");
    write_query_file("/tmp/test_queries/query0000.txt", "aaa\nbbb\n");
    write_query_file("/tmp/test_queries/query0001.txt", "ccc\nddd\neee\n");

    int count = 0;
    QuerySet *sets = query_load_sets("/tmp/test_queries", 10, &count);
    assert(sets != NULL);
    assert(count == 2);
    assert(sets[0].count == 2);
    assert(sets[1].count == 3);
    assert(strcmp(sets[0].terms[0], "aaa") == 0);
    assert(strcmp(sets[1].terms[2], "eee") == 0);
    query_sets_free(sets, count);

    system("rm -rf /tmp/test_queries");
    printf("  PASS: test_load_directory\n");
    tests_passed++;
}

static void test_load_max_sets(void)
{
    system("mkdir -p /tmp/test_queries2");
    write_query_file("/tmp/test_queries2/query0000.txt", "x\n");
    write_query_file("/tmp/test_queries2/query0001.txt", "y\n");
    write_query_file("/tmp/test_queries2/query0002.txt", "z\n");

    int count = 0;
    QuerySet *sets = query_load_sets("/tmp/test_queries2", 2, &count);
    assert(sets != NULL);
    assert(count == 2);
    query_sets_free(sets, count);

    system("rm -rf /tmp/test_queries2");
    printf("  PASS: test_load_max_sets\n");
    tests_passed++;
}

int main(void)
{
    printf("=== query.c tests ===\n");
    test_load_single_file();
    test_empty_file();
    test_trailing_newline();
    test_load_directory();
    test_load_max_sets();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails (won't compile — query.c missing)**

```bash
cd benchmarks/c-lusearch && make test_query_main
```

Expected: compile error, `query_load_file` undefined.

- [ ] **Step 3: Write query.c**

```c
#include "lusearch.h"
#include <dirent.h>

QuerySet *query_load_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return NULL;

    QuerySet *qs = TRACKED_MALLOC(sizeof(QuerySet));
    qs->count = 0;
    int capacity = 256;
    qs->terms = TRACKED_MALLOC((size_t)capacity * sizeof(char *));

    char *line = NULL;
    size_t line_cap = 0;
    ssize_t len;

    while ((len = getline(&line, &line_cap, f)) > 0) {
        /* Strip trailing newline/carriage return */
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            len--;
        if (len == 0) continue;
        line[len] = '\0';

        if (qs->count == capacity) {
            capacity *= 2;
            qs->terms = TRACKED_REALLOC(qs->terms, (size_t)capacity * sizeof(char *));
        }
        qs->terms[qs->count++] = TRACKED_STRDUP(line);
    }

    free(line);
    fclose(f);
    return qs;
}

void query_set_free(QuerySet *qs)
{
    if (!qs) return;
    for (int i = 0; i < qs->count; i++)
        TRACKED_FREE(qs->terms[i]);
    TRACKED_FREE(qs->terms);
    TRACKED_FREE(qs);
}

static int cmp_strings(const void *a, const void *b)
{
    return strcmp(*(const char **)a, *(const char **)b);
}

QuerySet *query_load_sets(const char *query_dir, int max_sets, int *out_count)
{
    DIR *d = opendir(query_dir);
    if (!d) return NULL;

    /* Collect filenames matching query*.txt, sort them */
    char **filenames = NULL;
    int file_count = 0;
    int file_cap = 0;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t nlen = strlen(ent->d_name);
        if (strncmp(ent->d_name, "query", 5) == 0 &&
            nlen > 4 && strcmp(ent->d_name + nlen - 4, ".txt") == 0) {
            if (file_count == file_cap) {
                file_cap = file_cap == 0 ? 64 : file_cap * 2;
                filenames = realloc(filenames, (size_t)file_cap * sizeof(char *));
            }
            filenames[file_count++] = strdup(ent->d_name);
        }
    }
    closedir(d);

    if (file_count == 0) {
        free(filenames);
        *out_count = 0;
        return NULL;
    }

    qsort(filenames, (size_t)file_count, sizeof(char *), cmp_strings);

    int load_count = file_count < max_sets ? file_count : max_sets;
    QuerySet *sets = TRACKED_MALLOC((size_t)load_count * sizeof(QuerySet));

    char path[1024];
    for (int i = 0; i < load_count; i++) {
        snprintf(path, sizeof(path), "%s/%s", query_dir, filenames[i]);
        QuerySet *loaded = query_load_file(path);
        sets[i] = *loaded;
        /* Free the wrapper only, not its contents — they're now in sets[i] */
        free(loaded);
    }

    /* Free filename strings */
    for (int i = 0; i < file_count; i++)
        free(filenames[i]);
    free(filenames);

    *out_count = load_count;
    return sets;
}

void query_sets_free(QuerySet *sets, int count)
{
    if (!sets) return;
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < sets[i].count; j++)
            TRACKED_FREE(sets[i].terms[j]);
        TRACKED_FREE(sets[i].terms);
    }
    TRACKED_FREE(sets);
}
```

- [ ] **Step 4: Run tests and verify they pass**

```bash
cd benchmarks/c-lusearch && make test_query_main && ./test_query_main
```

Expected: All 5 tests pass.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-lusearch/query.c benchmarks/c-lusearch/test_query_main.c
git commit -m "feat(c-lusearch): query file parser with tests"
```

---

### Task 3: Index reader

**Files:**
- Create: `benchmarks/c-lusearch/test_index_reader_main.c`
- Create: `benchmarks/c-lusearch/index_reader.c`

The binary index format (from c-luindex `writer.c`):
```
[uint32 num_terms][uint32 num_docs]
For each term (sorted alphabetically):
  [uint16 term_len][bytes term_data]
  [uint32 posting_count]
  For each posting:
    [uint32 doc_id][uint32 term_freq]
```

Doc lengths are computed from postings: `doc_lengths[d] = sum(term_freq for all terms where doc_id == d)`.

- [ ] **Step 1: Write test_index_reader_main.c**

```c
#include "lusearch.h"
#include <assert.h>
#include <math.h>

static int tests_passed = 0;

/* Helper: write a minimal binary index */
static void write_test_index(const char *dir)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/index.bin", dir);
    FILE *f = fopen(path, "wb");
    assert(f);

    /* 2 terms, 3 docs */
    uint32_t num_terms = 2, num_docs = 3;
    fwrite(&num_terms, 4, 1, f);
    fwrite(&num_docs, 4, 1, f);

    /* Term "alpha": appears in doc 0 (tf=2), doc 2 (tf=1) */
    uint16_t tlen = 5;
    fwrite(&tlen, 2, 1, f);
    fwrite("alpha", 1, 5, f);
    uint32_t pcount = 2;
    fwrite(&pcount, 4, 1, f);
    uint32_t d0 = 0, tf0 = 2, d2 = 2, tf1 = 1;
    fwrite(&d0, 4, 1, f); fwrite(&tf0, 4, 1, f);
    fwrite(&d2, 4, 1, f); fwrite(&tf1, 4, 1, f);

    /* Term "beta": appears in doc 0 (tf=1), doc 1 (tf=3) */
    tlen = 4;
    fwrite(&tlen, 2, 1, f);
    fwrite("beta", 1, 4, f);
    pcount = 2;
    fwrite(&pcount, 4, 1, f);
    uint32_t tf2 = 1, d1 = 1, tf3 = 3;
    fwrite(&d0, 4, 1, f); fwrite(&tf2, 4, 1, f);
    fwrite(&d1, 4, 1, f); fwrite(&tf3, 4, 1, f);

    fclose(f);
}

static void test_load_index(void)
{
    system("mkdir -p /tmp/test_index");
    write_test_index("/tmp/test_index");

    SearchIndex *idx = index_load("/tmp/test_index");
    assert(idx != NULL);
    assert(idx->num_terms == 2);
    assert(idx->num_docs == 3);

    /* Terms should be sorted */
    assert(strcmp(idx->terms[0].term, "alpha") == 0);
    assert(strcmp(idx->terms[1].term, "beta") == 0);

    /* Check postings */
    assert(idx->terms[0].doc_count == 2);
    assert(idx->terms[0].postings[0].doc_id == 0);
    assert(idx->terms[0].postings[0].term_freq == 2);
    assert(idx->terms[0].postings[1].doc_id == 2);

    assert(idx->terms[1].doc_count == 2);
    assert(idx->terms[1].postings[1].doc_id == 1);
    assert(idx->terms[1].postings[1].term_freq == 3);

    index_free_search(idx);
    system("rm -rf /tmp/test_index");
    printf("  PASS: test_load_index\n");
    tests_passed++;
}

static void test_doc_lengths(void)
{
    system("mkdir -p /tmp/test_index2");
    write_test_index("/tmp/test_index2");

    SearchIndex *idx = index_load("/tmp/test_index2");
    assert(idx != NULL);

    /* doc 0: alpha(2) + beta(1) = 3 */
    assert(fabsf(idx->doc_lengths[0] - 3.0f) < 0.01f);
    /* doc 1: beta(3) = 3 */
    assert(fabsf(idx->doc_lengths[1] - 3.0f) < 0.01f);
    /* doc 2: alpha(1) = 1 */
    assert(fabsf(idx->doc_lengths[2] - 1.0f) < 0.01f);
    /* avg = (3+3+1)/3 = 2.333 */
    assert(fabsf(idx->avg_doc_length - 7.0f / 3.0f) < 0.01f);

    index_free_search(idx);
    system("rm -rf /tmp/test_index2");
    printf("  PASS: test_doc_lengths\n");
    tests_passed++;
}

static void test_lookup(void)
{
    system("mkdir -p /tmp/test_index3");
    write_test_index("/tmp/test_index3");

    SearchIndex *idx = index_load("/tmp/test_index3");

    TermEntry *e = index_lookup(idx, "alpha");
    assert(e != NULL);
    assert(strcmp(e->term, "alpha") == 0);
    assert(e->doc_count == 2);

    e = index_lookup(idx, "beta");
    assert(e != NULL);
    assert(strcmp(e->term, "beta") == 0);

    e = index_lookup(idx, "gamma");
    assert(e == NULL);

    index_free_search(idx);
    system("rm -rf /tmp/test_index3");
    printf("  PASS: test_lookup\n");
    tests_passed++;
}

int main(void)
{
    printf("=== index_reader.c tests ===\n");
    test_load_index();
    test_doc_lengths();
    test_lookup();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd benchmarks/c-lusearch && make test_index_reader_main
```

Expected: compile error, `index_load` undefined.

- [ ] **Step 3: Write index_reader.c**

```c
#include "lusearch.h"
#include <errno.h>

static uint32_t read_u32(FILE *f)
{
    uint32_t v;
    fread(&v, sizeof(uint32_t), 1, f);
    return v;
}

static uint16_t read_u16(FILE *f)
{
    uint16_t v;
    fread(&v, sizeof(uint16_t), 1, f);
    return v;
}

SearchIndex *index_load(const char *index_dir)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/index.bin", index_dir);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", path, strerror(errno));
        return NULL;
    }

    SearchIndex *idx = TRACKED_MALLOC(sizeof(SearchIndex));

    idx->num_terms = read_u32(f);
    idx->num_docs  = read_u32(f);

    idx->terms = TRACKED_MALLOC((size_t)idx->num_terms * sizeof(TermEntry));

    for (uint32_t i = 0; i < idx->num_terms; i++) {
        uint16_t tlen = read_u16(f);
        idx->terms[i].term = TRACKED_MALLOC((size_t)tlen + 1);
        fread(idx->terms[i].term, 1, tlen, f);
        idx->terms[i].term[tlen] = '\0';

        idx->terms[i].doc_count = read_u32(f);
        idx->terms[i].postings = TRACKED_MALLOC(
            (size_t)idx->terms[i].doc_count * sizeof(Posting));

        for (uint32_t j = 0; j < idx->terms[i].doc_count; j++) {
            idx->terms[i].postings[j].doc_id    = read_u32(f);
            idx->terms[i].postings[j].term_freq  = read_u32(f);
        }
    }

    fclose(f);

    /* Compute doc lengths from postings */
    idx->doc_lengths = TRACKED_CALLOC(idx->num_docs, sizeof(float));
    for (uint32_t i = 0; i < idx->num_terms; i++) {
        for (uint32_t j = 0; j < idx->terms[i].doc_count; j++) {
            uint32_t did = idx->terms[i].postings[j].doc_id;
            idx->doc_lengths[did] += (float)idx->terms[i].postings[j].term_freq;
        }
    }

    /* Compute average doc length */
    float total = 0;
    for (uint32_t i = 0; i < idx->num_docs; i++)
        total += idx->doc_lengths[i];
    idx->avg_doc_length = idx->num_docs > 0 ? total / (float)idx->num_docs : 0;

    return idx;
}

TermEntry *index_lookup(const SearchIndex *idx, const char *term)
{
    /* Binary search on sorted term array */
    int lo = 0, hi = (int)idx->num_terms - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(idx->terms[mid].term, term);
        if (cmp == 0) return &idx->terms[mid];
        if (cmp < 0)  lo = mid + 1;
        else           hi = mid - 1;
    }
    return NULL;
}

void index_free_search(SearchIndex *idx)
{
    if (!idx) return;
    for (uint32_t i = 0; i < idx->num_terms; i++) {
        TRACKED_FREE(idx->terms[i].term);
        TRACKED_FREE(idx->terms[i].postings);
    }
    TRACKED_FREE(idx->terms);
    TRACKED_FREE(idx->doc_lengths);
    TRACKED_FREE(idx);
}
```

- [ ] **Step 4: Run tests and verify they pass**

```bash
cd benchmarks/c-lusearch && make test_index_reader_main && ./test_index_reader_main
```

Expected: All 3 tests pass.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-lusearch/index_reader.c benchmarks/c-lusearch/test_index_reader_main.c
git commit -m "feat(c-lusearch): index reader with binary search and doc length computation"
```

---

## Chunk 2: Searcher + main + integration

### Task 4: BM25 searcher with top-N heap

**Files:**
- Create: `benchmarks/c-lusearch/test_searcher_main.c`
- Create: `benchmarks/c-lusearch/searcher.c`

- [ ] **Step 1: Write test_searcher_main.c**

```c
#include "lusearch.h"
#include <assert.h>
#include <math.h>

static int tests_passed = 0;

static void test_bm25_basic(void)
{
    /* BM25 with known values:
       tf=2, df=1, N=10, dl=100, avgdl=100
       IDF = ln(1 + (10 - 1 + 0.5) / (1 + 0.5)) = ln(1 + 6.333) = ln(7.333) = 1.993
       score = 1.993 * (2 * 2.2) / (2 + 1.2 * (1 - 0.75 + 0.75 * 1.0))
             = 1.993 * 4.4 / (2 + 1.2) = 1.993 * 4.4 / 3.2 = 2.740
    */
    float s = bm25_score(2, 1, 10, 100.0f, 100.0f);
    assert(fabsf(s - 2.740f) < 0.01f);
    printf("  PASS: test_bm25_basic\n");
    tests_passed++;
}

static void test_bm25_short_doc(void)
{
    /* Short doc boosts score: dl=50, avgdl=100
       denom = tf + 1.2 * (1 - 0.75 + 0.75 * 0.5) = 2 + 1.2 * 0.625 = 2.75
       score = 1.993 * 4.4 / 2.75 = 3.189
    */
    float s = bm25_score(2, 1, 10, 50.0f, 100.0f);
    assert(fabsf(s - 3.189f) < 0.01f);
    printf("  PASS: test_bm25_short_doc\n");
    tests_passed++;
}

static void test_collector_basic(void)
{
    TopNCollector *col = collector_create(3);
    assert(col != NULL);
    assert(col->count == 0);
    assert(col->capacity == 3);

    collector_add(col, 1, 5.0f);
    collector_add(col, 2, 3.0f);
    collector_add(col, 3, 8.0f);
    assert(col->count == 3);

    /* Adding a lower score should not displace anything */
    collector_add(col, 4, 1.0f);
    assert(col->count == 3);

    /* Adding a higher score should displace the min (3.0) */
    collector_add(col, 5, 10.0f);
    assert(col->count == 3);

    /* Min-heap root should be 5.0 now (the new minimum after 3.0 was evicted) */
    assert(col->hits[0].score >= 4.99f);

    collector_free(col);
    printf("  PASS: test_collector_basic\n");
    tests_passed++;
}

static void test_collector_single(void)
{
    TopNCollector *col = collector_create(1);
    collector_add(col, 10, 1.0f);
    assert(col->count == 1);
    assert(col->hits[0].doc_id == 10);

    collector_add(col, 20, 5.0f);
    assert(col->count == 1);
    assert(col->hits[0].doc_id == 20);

    collector_add(col, 30, 2.0f);
    assert(col->count == 1);
    assert(col->hits[0].doc_id == 20);

    collector_free(col);
    printf("  PASS: test_collector_single\n");
    tests_passed++;
}

static void test_search_term_found(void)
{
    /* Build a small SearchIndex in memory */
    SearchIndex idx;
    idx.num_terms = 2;
    idx.num_docs = 3;
    idx.avg_doc_length = 7.0f / 3.0f;
    float dl[] = {3.0f, 3.0f, 1.0f};
    idx.doc_lengths = dl;

    Posting p_alpha[] = {{0, 2}, {2, 1}};
    Posting p_beta[]  = {{0, 1}, {1, 3}};
    TermEntry terms[] = {
        {"alpha", 2, p_alpha},
        {"beta",  2, p_beta}
    };
    idx.terms = terms;

    TopNCollector *col = search_term(&idx, "alpha", 10);
    assert(col != NULL);
    assert(col->count == 2);
    collector_free(col);

    col = search_term(&idx, "gamma", 10);
    assert(col != NULL);
    assert(col->count == 0);
    collector_free(col);

    printf("  PASS: test_search_term_found\n");
    tests_passed++;
}

int main(void)
{
    printf("=== searcher.c tests ===\n");
    test_bm25_basic();
    test_bm25_short_doc();
    test_collector_basic();
    test_collector_single();
    test_search_term_found();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd benchmarks/c-lusearch && make test_searcher_main
```

Expected: compile error, `bm25_score` undefined.

- [ ] **Step 3: Write searcher.c**

```c
#include "lusearch.h"
#include <math.h>

/* BM25 parameters (Lucene 9.x defaults) */
#define BM25_K1  1.2f
#define BM25_B   0.75f

float bm25_score(uint32_t tf, uint32_t df, uint32_t num_docs,
                 float dl, float avgdl)
{
    float idf = logf(1.0f + ((float)num_docs - (float)df + 0.5f) /
                             ((float)df + 0.5f));
    float tf_f = (float)tf;
    float norm_len = 1.0f - BM25_B + BM25_B * (dl / avgdl);
    float tf_score = (tf_f * (BM25_K1 + 1.0f)) /
                     (tf_f + BM25_K1 * norm_len);
    return idf * tf_score;
}

/* ── Min-heap for top-N collection ───────────────────────────────── */

TopNCollector *collector_create(int capacity)
{
    TopNCollector *col = TRACKED_MALLOC(sizeof(TopNCollector));
    col->hits = TRACKED_MALLOC((size_t)capacity * sizeof(ScoredDoc));
    col->count = 0;
    col->capacity = capacity;
    return col;
}

void collector_free(TopNCollector *col)
{
    if (!col) return;
    TRACKED_FREE(col->hits);
    TRACKED_FREE(col);
}

static void heap_sift_up(ScoredDoc *h, int i)
{
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (h[parent].score <= h[i].score) break;
        ScoredDoc tmp = h[parent];
        h[parent] = h[i];
        h[i] = tmp;
        i = parent;
    }
}

static void heap_sift_down(ScoredDoc *h, int n, int i)
{
    while (1) {
        int smallest = i;
        int left  = 2 * i + 1;
        int right = 2 * i + 2;
        if (left < n && h[left].score < h[smallest].score)
            smallest = left;
        if (right < n && h[right].score < h[smallest].score)
            smallest = right;
        if (smallest == i) break;
        ScoredDoc tmp = h[smallest];
        h[smallest] = h[i];
        h[i] = tmp;
        i = smallest;
    }
}

void collector_add(TopNCollector *col, uint32_t doc_id, float score)
{
    if (col->count < col->capacity) {
        col->hits[col->count].doc_id = doc_id;
        col->hits[col->count].score  = score;
        heap_sift_up(col->hits, col->count);
        col->count++;
    } else if (score > col->hits[0].score) {
        col->hits[0].doc_id = doc_id;
        col->hits[0].score  = score;
        heap_sift_down(col->hits, col->count, 0);
    }
}

/* ── Per-term search ─────────────────────────────────────────────── */

TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n)
{
    TopNCollector *col = collector_create(top_n);

    TermEntry *entry = index_lookup(idx, term);
    if (!entry) return col;  /* no hits, empty collector */

    for (uint32_t i = 0; i < entry->doc_count; i++) {
        uint32_t doc_id = entry->postings[i].doc_id;
        uint32_t tf     = entry->postings[i].term_freq;
        float dl        = idx->doc_lengths[doc_id];
        float score = bm25_score(tf, entry->doc_count, idx->num_docs,
                                 dl, idx->avg_doc_length);
        collector_add(col, doc_id, score);
    }

    return col;
}
```

- [ ] **Step 4: Run tests and verify they pass**

```bash
cd benchmarks/c-lusearch && make test_searcher_main && ./test_searcher_main
```

Expected: All 5 tests pass.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-lusearch/searcher.c benchmarks/c-lusearch/test_searcher_main.c
git commit -m "feat(c-lusearch): BM25 scorer and top-N min-heap with tests"
```

---

### Task 5: Main program with CLI and threading

**Files:**
- Create: `benchmarks/c-lusearch/lusearch.c`

- [ ] **Step 1: Write lusearch.c**

```c
#include "lusearch.h"
#include <time.h>
#include <pthread.h>
#include <sys/stat.h>
#include <errno.h>

#define NUM_SIZE_BUCKETS 8
static const char *bucket_labels[NUM_SIZE_BUCKETS] = {
    "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
};

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s (-s <size> | --index <dir> --queries <dir> -q <N>) [options]\n", prog);
    fprintf(stderr, "\nPreset mode:\n");
    fprintf(stderr, "  -s <size>          Use preset: small, default, large\n");
    fprintf(stderr, "\nManual mode:\n");
    fprintf(stderr, "  --index <dir>      Directory containing c-luindex index.bin\n");
    fprintf(stderr, "  --queries <dir>    Directory containing query*.txt files\n");
    fprintf(stderr, "  -q <N>             Number of query sets to process\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -n <N>             Number of iterations (default: 1)\n");
    fprintf(stderr, "  -t <N>             Number of threads (default: 1)\n");
    fprintf(stderr, "  --top <N>          Top-N results per query (default: 10)\n");
    fprintf(stderr, "  --output <dir>     Output directory (default: scratch)\n");
    fprintf(stderr, "  --alloc-stats      Print allocation statistics (accurate with -t 1)\n");
}

/* ── Result writing ──────────────────────────────────────────────── */

static void write_results(FILE *out, const char *term, TopNCollector *col)
{
    fprintf(out, "%s\t%d\n", term, col->count);
    /* Sort hits by score descending for output (extract from heap) */
    /* Simple: copy and sort since N is small */
    ScoredDoc *sorted = TRACKED_MALLOC((size_t)col->count * sizeof(ScoredDoc));
    memcpy(sorted, col->hits, (size_t)col->count * sizeof(ScoredDoc));
    /* Selection sort (N<=10, not worth qsort) */
    for (int i = 0; i < col->count; i++) {
        int best = i;
        for (int j = i + 1; j < col->count; j++)
            if (sorted[j].score > sorted[best].score) best = j;
        if (best != i) {
            ScoredDoc tmp = sorted[i];
            sorted[i] = sorted[best];
            sorted[best] = tmp;
        }
    }
    for (int i = 0; i < col->count; i++)
        fprintf(out, "  %d\t%u\t%.6f\n", i + 1, sorted[i].doc_id, sorted[i].score);
    TRACKED_FREE(sorted);
}

/* ── Worker thread ───────────────────────────────────────────────── */

static void *search_worker(void *arg)
{
    ThreadCtx *ctx = (ThreadCtx *)arg;

    char outpath[1024];
    snprintf(outpath, sizeof(outpath), "%s/lusearch.out%d",
             ctx->output_dir, ctx->thread_id);
    FILE *out = fopen(outpath, "w");
    if (!out) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", outpath, strerror(errno));
        return NULL;
    }

    for (int i = 0; i < ctx->num_sets; i++) {
        QuerySet *qs = &ctx->query_sets[i];
        for (int j = 0; j < qs->count; j++) {
            TopNCollector *col = search_term(ctx->index, qs->terms[j], ctx->top_n);
            write_results(out, qs->terms[j], col);
            collector_free(col);
        }
    }

    fclose(out);
    return NULL;
}

int main(int argc, char **argv)
{
    const char *size_name = NULL;
    const char *index_dir = NULL;
    const char *query_dir = NULL;
    const char *output_dir = "scratch";
    int num_query_sets = 0;
    int num_iterations = 1;
    int num_threads = 1;
    int top_n = 10;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]); return 0;
        } else if (strcmp(argv[i], "-s") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -s requires a size\n"); return 1; }
            size_name = argv[i];
        } else if (strcmp(argv[i], "--index") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --index requires a path\n"); return 1; }
            index_dir = argv[i];
        } else if (strcmp(argv[i], "--queries") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --queries requires a path\n"); return 1; }
            query_dir = argv[i];
        } else if (strcmp(argv[i], "-q") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -q requires a number\n"); return 1; }
            num_query_sets = atoi(argv[i]);
        } else if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -n requires a number\n"); return 1; }
            num_iterations = atoi(argv[i]);
        } else if (strcmp(argv[i], "-t") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -t requires a number\n"); return 1; }
            num_threads = atoi(argv[i]);
        } else if (strcmp(argv[i], "--top") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --top requires a number\n"); return 1; }
            top_n = atoi(argv[i]);
        } else if (strcmp(argv[i], "--output") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --output requires a path\n"); return 1; }
            output_dir = argv[i];
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            track_allocs = 1;
        } else {
            fprintf(stderr, "ERROR: unknown argument '%s'\n", argv[i]);
            usage(argv[0]); return 1;
        }
    }

    /* Resolve size presets */
    if (size_name) {
        if (index_dir || query_dir) {
            fprintf(stderr, "ERROR: -s and --index/--queries are mutually exclusive\n");
            return 1;
        }
        query_dir = "data/queries";
        if (strcmp(size_name, "small") == 0) {
            index_dir = "../c-luindex/index";
            num_query_sets = 8;
        } else if (strcmp(size_name, "default") == 0) {
            index_dir = "../c-luindex/index";
            num_query_sets = 2048;
        } else if (strcmp(size_name, "large") == 0) {
            index_dir = "../c-luindex/index";
            num_query_sets = 2048;
        } else {
            fprintf(stderr, "ERROR: unknown size '%s'\n", size_name);
            return 1;
        }
    }

    if (!index_dir || !query_dir) {
        fprintf(stderr, "ERROR: specify -s <size> or --index + --queries\n");
        usage(argv[0]); return 1;
    }
    if (num_query_sets <= 0) {
        fprintf(stderr, "ERROR: specify -q <N> or use -s preset\n");
        return 1;
    }

    const char *display_name = size_name ? size_name : "custom";
    printf("===== C lusearch %s starting =====\n", display_name);
    printf("  Threads: %d, Query sets: %d, Top-N: %d, Iterations: %d\n",
           num_threads, num_query_sets, top_n, num_iterations);

    /* Load index (once, shared across iterations and threads) */
    printf("Loading index from %s...\n", index_dir);
    SearchIndex *idx = index_load(index_dir);
    if (!idx) { fprintf(stderr, "ERROR: failed to load index\n"); return 1; }
    printf("  %u terms, %u docs, avg doc length %.1f\n",
           idx->num_terms, idx->num_docs, idx->avg_doc_length);

    /* Load queries */
    printf("Loading queries from %s...\n", query_dir);
    int total_sets = 0;
    QuerySet *all_sets = query_load_sets(query_dir, num_query_sets, &total_sets);
    if (!all_sets || total_sets == 0) {
        fprintf(stderr, "ERROR: no query files found in %s\n", query_dir);
        return 1;
    }
    printf("  Loaded %d query sets\n", total_sets);

    /* Create output directory */
    mkdir(output_dir, 0755);

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    for (int iter = 0; iter < num_iterations; iter++) {
        struct timespec t_start, t_end;
        clock_gettime(CLOCK_MONOTONIC, &t_start);

        if (num_threads == 1) {
            /* Single-threaded: avoid pthread overhead */
            ThreadCtx ctx = {
                .index = idx, .query_sets = all_sets, .num_sets = total_sets,
                .thread_id = 0, .output_dir = output_dir, .top_n = top_n
            };
            search_worker(&ctx);
        } else {
            /* Multi-threaded: divide query sets across threads */
            pthread_t *threads = malloc((size_t)num_threads * sizeof(pthread_t));
            ThreadCtx *ctxs = malloc((size_t)num_threads * sizeof(ThreadCtx));

            int sets_per_thread = total_sets / num_threads;
            int remainder = total_sets % num_threads;
            int offset = 0;

            for (int t = 0; t < num_threads; t++) {
                int n = sets_per_thread + (t < remainder ? 1 : 0);
                ctxs[t] = (ThreadCtx){
                    .index = idx, .query_sets = &all_sets[offset], .num_sets = n,
                    .thread_id = t, .output_dir = output_dir, .top_n = top_n
                };
                offset += n;
                pthread_create(&threads[t], NULL, search_worker, &ctxs[t]);
            }

            for (int t = 0; t < num_threads; t++)
                pthread_join(threads[t], NULL);

            free(threads);
            free(ctxs);
        }

        clock_gettime(CLOCK_MONOTONIC, &t_end);
        double elapsed = (double)(t_end.tv_sec - t_start.tv_sec) +
                          (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;
        printf("Iteration %d/%d: %.3fs\n", iter + 1, num_iterations, elapsed);
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);
    double total_elapsed = (double)(t_total_end.tv_sec - t_total_start.tv_sec) +
                           (double)(t_total_end.tv_nsec - t_total_start.tv_nsec) / 1e9;
    long total_msec = (long)(total_elapsed * 1000);

    printf("===== C lusearch %s PASSED in %ld msec =====\n", display_name, total_msec);

    int total_queries = 0;
    for (int i = 0; i < total_sets; i++)
        total_queries += all_sets[i].count;

    printf("\nSummary:\n");
    printf("  Size:         %s\n", display_name);
    printf("  Iterations:   %d\n", num_iterations);
    printf("  Threads:      %d\n", num_threads);
    printf("  Query sets:   %d\n", total_sets);
    printf("  Total queries:%d\n", total_queries);
    printf("  Index terms:  %u\n", idx->num_terms);
    printf("  Index docs:   %u\n", idx->num_docs);
    printf("  Total time:   %.3f seconds\n", total_elapsed);
    if (num_iterations > 1)
        printf("  Average:      %.3f seconds/iteration\n", total_elapsed / num_iterations);

    if (track_allocs) {
        printf("\nAllocation Statistics:\n");
        printf("  malloc calls: %ld\n", alloc_count);
        printf("  free calls:   %ld\n", free_count);
        printf("  total bytes:  %ld (%.2f MB)\n",
               alloc_bytes, (double)alloc_bytes / (1024 * 1024));
        printf("  Size distribution:\n");
        for (int i = 0; i < NUM_SIZE_BUCKETS; i++) {
            if (alloc_by_bucket[i] > 0)
                printf("    %8s bytes: %ld allocations\n",
                       bucket_labels[i], alloc_by_bucket[i]);
        }
    }

    query_sets_free(all_sets, total_sets);
    index_free_search(idx);

    return 0;
}
```

- [ ] **Step 2: Build the full binary**

```bash
cd benchmarks/c-lusearch && make
```

Expected: compiles and links successfully.

- [ ] **Step 3: Verify help output**

```bash
cd benchmarks/c-lusearch && ./lusearch --help
```

Expected: prints usage with all options.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-lusearch/lusearch.c
git commit -m "feat(c-lusearch): main program with CLI, threading, and size presets"
```

---

### Task 6: Data setup and end-to-end test

**Files:**
- Create: `benchmarks/c-lusearch/benchmark.sh`

- [ ] **Step 1: Setup data (queries + build index)**

```bash
cd benchmarks/c-lusearch && make setup-data
cd benchmarks/c-luindex && make && ./luindex -s small
```

The first command copies query files. The second builds the c-luindex index that c-lusearch reads.

- [ ] **Step 2: Run c-lusearch end-to-end (small, single-threaded)**

```bash
cd benchmarks/c-lusearch && ./lusearch -s small -t 1 --alloc-stats
```

Expected: loads index, runs 8 query sets x 256 terms, prints allocation stats, writes `scratch/lusearch.out0`.

- [ ] **Step 3: Verify output file was written**

```bash
head -20 benchmarks/c-lusearch/scratch/lusearch.out0
```

Expected: tab-separated output with term, hit count, and ranked (doc_id, score) rows.

- [ ] **Step 4: Run multi-threaded**

```bash
cd benchmarks/c-lusearch && ./lusearch -s small -t 4
```

Expected: creates `scratch/lusearch.out{0,1,2,3}`, completes without errors.

- [ ] **Step 5: Write benchmark.sh**

```bash
#!/bin/bash
# benchmark.sh — Head-to-head comparison: C lusearch vs Java DaCapo lusearch
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DACAPO_JAR="$SCRIPT_DIR/../dacapo-23.11-MR2-chopin.jar"

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

echo "============================================"
echo "  C lusearch vs Java DaCapo lusearch"
echo "  Size: $SIZE  Iterations: $ITERS  Threads: $THREADS"
echo "============================================"
echo ""

# Ensure c-luindex index exists
if [ ! -f "$SCRIPT_DIR/../c-luindex/index/index.bin" ]; then
    echo "Building c-luindex index first..."
    cd "$SCRIPT_DIR/../c-luindex" && make -s && ./luindex -s "$SIZE"
    cd "$SCRIPT_DIR"
fi

echo "=== C lusearch ==="
cd "$SCRIPT_DIR"
time ./lusearch -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "=== Java DaCapo lusearch (G1GC) ==="
time java -XX:+UseG1GC -jar "$DACAPO_JAR" lusearch -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "============================================"
echo "  Done. Compare elapsed times above."
echo "============================================"
```

- [ ] **Step 6: Make benchmark.sh executable and commit**

```bash
chmod +x benchmarks/c-lusearch/benchmark.sh
git add benchmarks/c-lusearch/benchmark.sh
git add benchmarks/c-lusearch/  # catch any remaining files
git commit -m "feat(c-lusearch): benchmark script and end-to-end integration"
```

---

### Task 7: Run all tests and verify

- [ ] **Step 1: Run full test suite**

```bash
cd benchmarks/c-lusearch && make clean && make && make test
```

Expected: All 3 test binaries compile and pass (13 total tests).

- [ ] **Step 2: Run with alloc-stats to verify allocation tracking**

```bash
cd benchmarks/c-lusearch && ./lusearch -s small -t 1 --alloc-stats
```

Expected: reports malloc/free counts and size distribution. The per-query allocations (TopNCollector + heap array) should show up in the 0-16 and 17-32 byte buckets.

- [ ] **Step 3: Run benchmark comparison**

```bash
cd benchmarks/c-lusearch && ./benchmark.sh small 1 1
```

Expected: both C and Java versions complete, with timing output.

- [ ] **Step 4: Final commit with any fixes**

If any fixes were needed during testing, commit them:

```bash
git add -A benchmarks/c-lusearch/
git commit -m "fix(c-lusearch): post-integration test fixes"
```
