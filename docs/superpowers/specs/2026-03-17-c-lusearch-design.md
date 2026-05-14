# c-lusearch: C Implementation of DaCapo lusearch

## Purpose

C implementation of the DaCapo lusearch benchmark for the Hertz & Berger (OOPSLA 2005) replication study. Serves as a ground-truth explicit memory management baseline alongside c-luindex. Lusearch has the highest allocation rate (23,556 bytes/usec, #1/20) and highest memory turnover (1,211x, #1/20) of all DaCapo benchmarks, spending 32% of time in GC pauses — making it the most GC-intensive benchmark in the suite.

## Architecture

```
c-luindex (build phase)              c-lusearch (search phase)
┌──────────────────────────┐         ┌──────────────────────────────────┐
│ Wikipedia articles       │         │ Load binary index from disk      │
│ → tokenize               │         │ Load doc lengths (for BM25)      │
│ → build inverted index   │──index──│ Parse DaCapo query files         │
│ → write binary index     │  files  │ Spawn N worker threads           │
│ → write doc lengths file │         │ Each thread: query → score → sort│
└──────────────────────────┘         │ → write lusearch.outN results    │
                                     └──────────────────────────────────┘
```

c-lusearch depends on c-luindex to build and serialize the inverted index. The index is read-only at search time — no locks needed.

## File Structure

```
benchmarks/c-lusearch/
├── Makefile           # Build system (same pattern as c-luindex)
├── lusearch.h         # Data structures, prototypes, tracking macros
├── lusearch.c         # Main: CLI, size presets, thread spawn, timing
├── index_reader.c     # Load binary index + doc lengths from c-luindex
├── searcher.c         # BM25 scoring, top-N collection, per-term search
├── query.c            # Parse DaCapo query files (one term per line)
├── alloc_track.c      # Allocation tracking (copy from c-luindex)
├── benchmark.sh       # C vs Java comparison runner
├── test_*_main.c      # Unit tests per module
└── data/              # Symlink or copy of query files
```

## Data Structures

### Index (loaded from c-luindex binary output)

```c
typedef struct {
    uint32_t doc_id;
    uint32_t term_freq;
} Posting;

typedef struct {
    char *term;
    uint32_t doc_count;
    Posting *postings;          // array of (doc_id, term_freq)
} TermEntry;

typedef struct {
    TermEntry *terms;           // sorted array (binary search lookup)
    uint32_t num_terms;
    uint32_t num_docs;
    float *doc_lengths;         // token count per doc (for BM25 dl)
    float avg_doc_length;       // precomputed average
} SearchIndex;
```

### Per-Query (short-lived — this is the allocation pressure)

```c
typedef struct {
    uint32_t doc_id;
    float score;
} ScoredDoc;

typedef struct {
    ScoredDoc *hits;            // min-heap for top-N
    uint32_t count;
    uint32_t capacity;          // N (e.g. 10)
} TopNCollector;
```

### Queries

```c
typedef struct {
    char **terms;
    uint32_t count;
} QuerySet;
```

### Threading

```c
typedef struct {
    const SearchIndex *index;   // shared, read-only
    QuerySet *query_sets;       // this thread's slice
    uint32_t num_sets;
    int thread_id;
    const char *output_dir;
    // per-thread alloc stats (if enabled)
    uint64_t alloc_count;
    uint64_t alloc_bytes;
    uint64_t free_count;
} ThreadCtx;
```

## Scoring: BM25

Lucene 9.x default scoring model. Parameters: `k1 = 1.2`, `b = 0.75`.

```
IDF(term) = ln(1 + (N - df + 0.5) / (df + 0.5))

score(term, doc) = IDF(term) * (tf * (k1 + 1)) / (tf + k1 * (1 - b + b * dl / avgdl))

where:
  N     = total document count
  df    = number of docs containing term
  tf    = term frequency in this doc
  dl    = document length (token count)
  avgdl = average document length
```

## Top-N Collection

Use a min-heap of size N (default 10). For each posting in a term's posting list:
1. Compute BM25 score
2. If heap not full, insert
3. If score > heap min, replace min and sift down

This allocates one `TopNCollector` per query term (heap array of N `ScoredDoc`), freed after writing results.

## Threading Model

```c
// Main thread:
// 1. Load index (shared)
// 2. Load all query sets
// 3. Divide query sets across threads (round-robin or contiguous chunks)
// 4. Spawn threads
// 5. Each thread searches its query sets, writes to lusearch.out<thread_id>
// 6. Join threads, report timing

void *search_worker(void *arg) {
    ThreadCtx *ctx = arg;
    FILE *out = fopen("lusearch.out<id>", "w");
    for (int i = 0; i < ctx->num_sets; i++) {
        QuerySet *qs = &ctx->query_sets[i];
        for (int j = 0; j < qs->count; j++) {
            TopNCollector *top = search_term(ctx->index, qs->terms[j]);
            write_results(out, qs->terms[j], top);
            collector_free(top);
        }
    }
    fclose(out);
}
```

No synchronization needed: index is read-only, each thread writes its own file, allocations are thread-local.

## CLI Interface

```
Usage: lusearch [options]

Preset mode:
  ./lusearch -s {small|default|large} [-n iters] [-t threads] [--output dir] [--alloc-stats]

Manual mode:
  ./lusearch --index <dir> --queries <dir> -q <num_querysets> [-t threads] [--output dir] [--alloc-stats]

Options:
  -s <size>         Size preset: small, default, large
  -n <iters>        Number of iterations (default: 1)
  -t <threads>      Number of search threads (default: 1)
  -q <querysets>    Total number of query sets to process
  --index <dir>     Directory containing c-luindex binary index
  --queries <dir>   Directory containing query*.txt files
  --output <dir>    Output directory for result files (default: scratch/)
  --top <N>         Number of top results per query (default: 10)
  --alloc-stats     Print allocation statistics
```

## Size Presets

| Size | Query sets | Index source | Default threads |
|------|-----------|-------------|-----------------|
| `small` | 8 | c-luindex small index | 1 |
| `default` | 2048 | c-luindex default index | nproc |
| `large` | 2048 | c-luindex large index | nproc |

Query files come from DaCapo's `dat/lusearch/queries/` directory (256 terms per file).

## Changes Required to c-luindex

c-luindex's `writer.c` already writes a binary index with sorted terms. Two additions:

1. **Doc lengths file** (`doclengths.bin`): Array of `uint32_t` token counts, one per document. Written during indexing alongside the binary index. Needed for BM25's `dl` term.

2. **Num-docs in index header**: Already present (`[uint32 num_terms][uint32 num_docs]`). Sufficient.

No changes to existing binary format — just an additional output file.

## Output Format

Per-thread output file `lusearch.outN`:

```
<term>\t<num_hits>
  <rank>\t<doc_id>\t<score>
  <rank>\t<doc_id>\t<score>
  ...
<term>\t<num_hits>
  ...
```

## Allocation Profile (Expected)

Per query term (hot path):
- 1 `TopNCollector` struct (malloc)
- 1 heap array of N `ScoredDoc` (malloc)
- 1 result formatting buffer (optional, could use stack)
- 2 frees after output

With `small` (8 sets x 256 terms = 2,048 queries): ~6K short-lived allocations.
With `default` (2,048 sets x 256 terms = 524,288 queries): ~1.5M short-lived allocations.

Additional one-time allocations for index loading: term strings, posting arrays, doc lengths array.

## Build System (Makefile)

Same pattern as c-luindex:

```makefile
CC ?= gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lpthread -lm

# Default target: glibc malloc
all: lusearch

# Auto-detect allocator variants
lusearch_mimalloc lusearch_jemalloc lusearch_tcmalloc

# Tests
test: test_index_reader test_searcher test_query

# Benchmark
benchmark: benchmark.sh
```

## Testing

| Test | What it validates |
|------|-------------------|
| `test_index_reader_main.c` | Binary index loading, term lookup, doc lengths |
| `test_searcher_main.c` | BM25 scoring correctness, top-N heap behavior |
| `test_query_main.c` | Query file parsing, edge cases |
| `benchmark.sh` | C vs Java lusearch head-to-head timing |

## Validation

1. **Scoring correctness**: Compute BM25 by hand for a few known (term, doc) pairs, compare with c-lusearch output.
2. **Top-N correctness**: Verify heap produces correct top-10 for known posting lists.
3. **Cross-check**: Run same queries against c-lusearch index and compare result rankings (doc ordering may differ for equal scores, but top scores should match).
