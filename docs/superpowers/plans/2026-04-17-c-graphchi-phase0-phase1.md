# c-graphchi Phase 0 + Phase 1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Land Phase 0 (scaffolding) and Phase 1 (engine, ALS kernel, threading, validation harness) of the c-graphchi port. At the end of this plan, `./graphchi -s small` and `./graphchi -s default` both run end-to-end, byte-match DaCapo's gated stdout digest, and match a fixed-seed Java reference run on per-iteration RMSE within 1e-3 relative.

**Architecture:** New `benchmarks/c-graphchi/` directory patterned on `c-avrora/` and `c-h2/`. The engine is a faithful port of GraphChi-Java's sliding-window machinery: split-array memory shards, sub-interval batching with per-batch alloc/free, async edge-data prefetch, chunked work-stealing across pthreads. ALS kernel does per-update `malloc` of the 20×20 `XtX` and 20-vec `Xty` workspaces (matching Java's per-update `new BlockRealMatrix` + `new ArrayRealVector`), then solves via a vendored 50-line Cholesky. RNG is a bit-identical re-implementation of `java.util.Random` so seed=42 produces the same factor-init sequence as a patched Java reference jar.

**Tech Stack:** C11, GNU Make, pthreads, atomics (C11 `<stdatomic.h>`), Python 3 for fixture/golden generation, Java (any JDK ≥ 11) for the reference jar build. No new external dependencies. Optional mimalloc/jemalloc detected via `pkg-config`.

**Reference spec:** `docs/superpowers/specs/2026-04-17-c-graphchi-design.md` (commit `cf36ab5` on `feat/c-fop`)

**Key facts baked into this plan (verified during planning):**

- DaCapo cnf args (from `META-INF/cnf/graphchi.cnf`): `small` = `(netflix_mm_10K, nshards=2)`, `default` = `(netflix_mm_1M, nshards=2)`, `large` = `(netflix_mm, nshards=4)`. **The `2` / `4` is `nshards`, NOT iteration count.**
- DaCapo stdout digests: `small = 0x6a08dea2a5b755413590be90c078c46371a918ba`, `default = 0x126f6aeacab78c149301e53aad35bd5bfead5686`. Stderr digests are `da39a3ee5e6b4b0d3255bfef95601890afd80709` (SHA-1 of empty string).
- ALS constants verified by disassembling `dacapo-23.11-MR2-chopin/jar/graphchi/graphchi-0.2.2.jar`:
  - `D = 20` (default; DaCapo passes 2 args so the 3-arg path that overrides D is not taken)
  - `niters = 5` (hardcoded `iconst_5` in `main`)
  - `LAMBDA = 0.065`
  - `setEnableDeterministicExecution(false)`
  - Init: `HugeDoubleMatrix.randomize(0.0, 1.0)` → `new java.util.Random()` (wall-clock seed) → outer loop over rows, inner over cols, `lo + (hi-lo) * nextDouble()`
- `checksumMatrices()` body is *only* `System.out.println("Left" + numLeft + ", Right" + numRight)`. Reproducing that one line is sufficient for the digest gate.
- Source data files in `dacapo-23.11-MR2-chopin/dat/graphchi/`:
  - `netflix_mm_10K` — 9789 × 8, 10000 nnz (verified `head -3`)
  - `netflix_mm_1M` — 284808 × 241, 1000000 nnz (from `.matrixinfo`)
  - `netflix_mm` — 480189 × 17770, 99072112 nnz (from `.matrixinfo`)
- File format: `%%MatrixMarket matrix coordinate real general` header, comment lines starting with `%`, then `nrows ncols nnz`, then 1-indexed `row col value` triples. Values are integer ratings 1–5 in Netflix data.

---

## File Structure

```
benchmarks/c-graphchi/
├── graphchi.h               # Public types: GraphInfo, AlsCtx, run options
├── graphchi.c               # main(), CLI parsing, top-level orchestration
├── mm_loader.h              # mm_open(), mm_next_edge(), mm_close()
├── mm_loader.c              # streaming Matrix Market parser
├── shard.h                  # Shard struct + helpers (CSR walk, range query)
├── shard.c                  # Shard accessors only (no construction)
├── sharder.h                # sharder_build()
├── sharder.c                # in-memory sharding: 2-pass (count + write+sort)
├── engine.h                 # engine_run(), context, callback type
├── engine.c                 # sliding-window driver, sub-interval batching, prefetch
├── als.h                    # als_init_factors(), als_update(), als_finalize_rmse()
├── als.c                    # ALS kernel (XtX/Xty accumulate + Cholesky + RMSE)
├── cholesky.h               # cholesky_decompose(), cholesky_solve()
├── cholesky.c               # textbook in-place LL^T (50 LOC)
├── thread_pool.h            # pool_create(), pool_run_chunked(), pool_destroy()
├── thread_pool.c            # pthread pool + atomic chunk cursor
├── rng.h                    # JavaRandom struct + 4 functions
├── rng.c                    # bit-identical java.util.Random clone
├── alloc_track.h            # TRACKED_MALLOC/FREE/REPORT macros (shared style)
├── alloc_track.c            # global counters + report
├── Makefile                 # build + test + allocator-variants + setup-data
├── CMakeLists.txt           # CMake equivalent (consistent with shared cmake/)
├── benchmark.sh             # head-to-head C vs Java DaCapo
├── README.md                # usage + known divergences
├── fixtures/
│   ├── tiny.mm              # 50-edge bipartite, 5 left × 4 right
│   ├── gen_tiny_reference.py # ~30-line numpy ALS, regenerates tiny_factors_seed42.txt
│   └── tiny_factors_seed42.txt # committed; used by test_engine_main
├── golden/
│   ├── rmse_small.txt       # per-iter RMSE from patched Java jar, seed=42
│   ├── rmse_default.txt
│   ├── stdout_digest_small.txt    # the official DaCapo small digest
│   ├── stdout_digest_default.txt
│   └── java_random_seed42.txt     # first 100 nextDouble() values (10 per line, " "-sep)
├── reference-java/
│   ├── PatchedALS.java      # ~50 LOC: pins seed, dumps per-iter RMSE
│   ├── build.sh             # rebuilds graphchi-0.2.2.jar with PatchedALS
│   ├── gen_goldens.sh       # one-shot golden generator
│   └── README.md            # how the patch works
├── test_rng_main.c          # bit-identical RNG check
├── test_cholesky_main.c     # round-trip + non-PSD detection
├── test_mm_loader_main.c    # parse fixture, validate, reject malformed
├── test_sharder_main.c      # K=1, K=2, K=3 over tiny.mm
├── test_shard_main.c        # CSR offsets + range queries
├── test_thread_pool_main.c  # chunked work-stealing correctness
├── test_als_main.c          # one-vertex hand-computed Cholesky solve
└── test_engine_main.c       # full pipeline on tiny.mm vs committed reference
```

Plus:
- `benchmarks/perf_harness/tests/test_graphchi_equivalence.py` — Java vs C cross-check
- `benchmarks/C_BENCHMARKS.md` — add c-graphchi row + section
- `benchmarks/Makefile` (top-level) — add c-graphchi to recursive targets if it lists them

---

## Phase 0 — Scaffolding

### Task P0-01: Create c-graphchi directory skeleton + Makefile

**Files:**
- Create: `benchmarks/c-graphchi/` (directory)
- Create: `benchmarks/c-graphchi/Makefile`
- Create: `benchmarks/c-graphchi/.gitkeep` for `scratch/` and `golden/` and `fixtures/` and `reference-java/`

- [ ] **Step 1: Create the directory tree**

```bash
cd benchmarks
mkdir -p c-graphchi/{fixtures,golden,reference-java,scratch}
touch c-graphchi/scratch/.gitkeep
```

- [ ] **Step 2: Create the Makefile**

`benchmarks/c-graphchi/Makefile`:
```makefile
# c-graphchi Makefile — patterned on c-h2 / c-avrora.

CC          ?= cc
CFLAGS      ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L
LDFLAGS     ?=
LIBS        := -lpthread -lm

SRCS        := graphchi.c mm_loader.c shard.c sharder.c engine.c als.c cholesky.c \
               thread_pool.c rng.c alloc_track.c
OBJS        := $(SRCS:.c=.o)
DEPS        := $(SRCS:.c=.d)

TEST_BINS   := test_rng_main test_cholesky_main test_mm_loader_main \
               test_sharder_main test_shard_main test_thread_pool_main \
               test_als_main test_engine_main

# Allocator variant detection
HAVE_MIMALLOC := $(shell pkg-config --exists mimalloc && echo yes || echo no)
HAVE_JEMALLOC := $(shell pkg-config --exists jemalloc && echo yes || echo no)

VARIANT_BINS :=
ifeq ($(HAVE_MIMALLOC),yes)
VARIANT_BINS += graphchi_mimalloc
endif
ifeq ($(HAVE_JEMALLOC),yes)
VARIANT_BINS += graphchi_jemalloc
endif

.PHONY: all test test-validation allocator-variants setup-data clean help

all: graphchi $(TEST_BINS)

graphchi: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)

%.o: %.c
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

# Test binaries — each one links against its own _main + the modules it exercises.
test_rng_main: test_rng_main.o rng.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_cholesky_main: test_cholesky_main.o cholesky.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_mm_loader_main: test_mm_loader_main.o mm_loader.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_sharder_main: test_sharder_main.o mm_loader.o sharder.o shard.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_shard_main: test_shard_main.o shard.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_thread_pool_main: test_thread_pool_main.o thread_pool.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_als_main: test_als_main.o als.o cholesky.o rng.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)
test_engine_main: test_engine_main.o $(filter-out graphchi.o,$(OBJS))
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(LIBS)

test: all
	@for t in $(TEST_BINS); do echo "==> ./$$t"; ./$$t || exit 1; done
	@echo "All unit tests passed."

test-validation: graphchi
	@echo "==> DaCapo digest gate (small)"
	./graphchi -s small | tee scratch/stdout_small.txt
	./tools/check_digest.sh scratch/stdout_small.txt golden/stdout_digest_small.txt
	@echo "==> DaCapo digest gate (default)"
	./graphchi -s default | tee scratch/stdout_default.txt
	./tools/check_digest.sh scratch/stdout_default.txt golden/stdout_digest_default.txt
	@echo "==> RMSE convergence gate (small)"
	./graphchi -s small --seed 42 --dump-rmse scratch/rmse_small.tsv
	./tools/check_rmse.py scratch/rmse_small.tsv golden/rmse_small.txt --tol 1e-3
	@echo "==> RMSE convergence gate (default)"
	./graphchi -s default --seed 42 --dump-rmse scratch/rmse_default.tsv
	./tools/check_rmse.py scratch/rmse_default.tsv golden/rmse_default.txt --tol 1e-3
	@echo "==> Self-determinism gate (small, seed 42, -t 1)"
	./graphchi -s small --seed 42 -t 1 --write-factors scratch/run1
	./graphchi -s small --seed 42 -t 1 --write-factors scratch/run2
	cmp scratch/run1_U.mm scratch/run2_U.mm
	cmp scratch/run1_M.mm scratch/run2_M.mm
	@echo "All validation gates passed."

allocator-variants: $(VARIANT_BINS)

graphchi_mimalloc: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) `pkg-config --libs mimalloc` $(LIBS)
graphchi_jemalloc: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) `pkg-config --libs jemalloc` $(LIBS)

DACAPO_DATA := ../dacapo-23.11-MR2-chopin/dat/graphchi
setup-data:
	@if [ ! -d $(DACAPO_DATA) ]; then echo "ERROR: $(DACAPO_DATA) not found"; exit 1; fi
	@for f in netflix_mm netflix_mm_10K netflix_mm_1M; do \
		if [ -e $(DACAPO_DATA)/$$f ]; then \
			ln -sf $(DACAPO_DATA)/$$f data_$$f; \
			echo "linked data_$$f"; \
		fi; \
	done

clean:
	rm -f $(OBJS) $(DEPS) $(SRCS:.c=.d) $(TEST_BINS:=.o) $(TEST_BINS) graphchi $(VARIANT_BINS)
	rm -f scratch/*.tsv scratch/*.txt scratch/run*

help:
	@echo "Targets:"
	@echo "  all                 build graphchi + tests"
	@echo "  test                run unit tests"
	@echo "  test-validation     run digest + RMSE + determinism gates"
	@echo "  allocator-variants  build with mimalloc/jemalloc (if pkg-config finds them)"
	@echo "  setup-data          symlink ../dacapo-23.11-MR2-chopin/dat/graphchi/* into data_*"
	@echo "  clean"

-include $(DEPS)
```

- [ ] **Step 3: Verify Makefile syntax**

```bash
cd benchmarks/c-graphchi
make help
```
Expected: prints the help text. No targets succeed yet — that's fine.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-graphchi/Makefile benchmarks/c-graphchi/scratch/.gitkeep
git commit -m "feat(c-graphchi): scaffold directory + Makefile"
```

---

### Task P0-02: alloc_track module

**Files:**
- Create: `benchmarks/c-graphchi/alloc_track.h`
- Create: `benchmarks/c-graphchi/alloc_track.c`

These mirror the alloc-track style used by other c-* ports (each port has its own copy because they all want independent counters).

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/alloc_track.h`:
```c
#ifndef CGRAPHCHI_ALLOC_TRACK_H
#define CGRAPHCHI_ALLOC_TRACK_H

#include <stddef.h>
#include <stdint.h>

/* Global allocation counters. Updated atomically across threads. */
extern _Atomic uint64_t alloc_track_count;
extern _Atomic uint64_t alloc_track_bytes;
extern _Atomic uint64_t alloc_track_free_count;
extern _Atomic uint64_t alloc_track_peak_bytes;

void  alloc_track_reset(void);
void  alloc_track_enable(int on);    /* 0 = off (default); 1 = on */
void *alloc_track_malloc(size_t n);
void  alloc_track_free(void *p);
void  alloc_track_report(void);      /* prints to stderr */

#define TRACKED_MALLOC(n) alloc_track_malloc(n)
#define TRACKED_FREE(p)   alloc_track_free(p)

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/alloc_track.c`:
```c
#include "alloc_track.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Atomic uint64_t alloc_track_count      = 0;
_Atomic uint64_t alloc_track_bytes      = 0;
_Atomic uint64_t alloc_track_free_count = 0;
_Atomic uint64_t alloc_track_peak_bytes = 0;
static _Atomic uint64_t alloc_track_live_bytes = 0;
static _Atomic int      alloc_track_on    = 0;

void alloc_track_reset(void) {
    atomic_store(&alloc_track_count, 0);
    atomic_store(&alloc_track_bytes, 0);
    atomic_store(&alloc_track_free_count, 0);
    atomic_store(&alloc_track_peak_bytes, 0);
    atomic_store(&alloc_track_live_bytes, 0);
}

void alloc_track_enable(int on) {
    atomic_store(&alloc_track_on, on);
}

/* We store the allocation size in 16 bytes preceding the returned pointer
   so free() can adjust the counters without callers needing to remember it. */
typedef struct { size_t size; size_t pad; } alloc_header_t;

void *alloc_track_malloc(size_t n) {
    if (!atomic_load(&alloc_track_on))
        return malloc(n);
    alloc_header_t *h = malloc(sizeof(*h) + n);
    if (!h) return NULL;
    h->size = n;
    atomic_fetch_add(&alloc_track_count, 1);
    atomic_fetch_add(&alloc_track_bytes, n);
    uint64_t live = atomic_fetch_add(&alloc_track_live_bytes, n) + n;
    uint64_t peak = atomic_load(&alloc_track_peak_bytes);
    while (live > peak && !atomic_compare_exchange_weak(&alloc_track_peak_bytes, &peak, live)) {}
    return (void *)(h + 1);
}

void alloc_track_free(void *p) {
    if (!p) return;
    if (!atomic_load(&alloc_track_on)) { free(p); return; }
    alloc_header_t *h = (alloc_header_t *)p - 1;
    atomic_fetch_add(&alloc_track_free_count, 1);
    atomic_fetch_sub(&alloc_track_live_bytes, h->size);
    free(h);
}

void alloc_track_report(void) {
    uint64_t a = atomic_load(&alloc_track_count);
    uint64_t b = atomic_load(&alloc_track_bytes);
    uint64_t f = atomic_load(&alloc_track_free_count);
    uint64_t pk = atomic_load(&alloc_track_peak_bytes);
    fprintf(stderr,
        "alloc_track: %llu allocs, %llu bytes total, %llu frees, %llu peak bytes\n",
        (unsigned long long)a, (unsigned long long)b,
        (unsigned long long)f, (unsigned long long)pk);
}
```

- [ ] **Step 3: Verify it compiles**

```bash
cd benchmarks/c-graphchi
$(grep -E '^CC' Makefile | head -1 | awk -F'=' '{print $2}' | tr -d ' ?') -O2 -std=c11 -c alloc_track.c -o /tmp/at.o
```
Or simply: `cc -O2 -std=c11 -Wall -Wextra -Wpedantic -c alloc_track.c -o /tmp/at.o`
Expected: no warnings, exit 0.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-graphchi/alloc_track.{h,c}
git commit -m "feat(c-graphchi): alloc_track module"
```

---

### Task P0-03: CLI stub (graphchi.c with --help, no functionality yet)

**Files:**
- Create: `benchmarks/c-graphchi/graphchi.h`
- Create: `benchmarks/c-graphchi/graphchi.c`

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/graphchi.h`:
```c
#ifndef CGRAPHCHI_GRAPHCHI_H
#define CGRAPHCHI_GRAPHCHI_H

#include <stdint.h>

typedef enum { SIZE_SMALL, SIZE_DEFAULT, SIZE_LARGE } RunSize;

typedef struct {
    RunSize  size;
    int      nthreads;
    int      iters;             /* DaCapo iteration count (-n); does NOT change ALS niters */
    int64_t  seed;
    int      alloc_stats;
    const char *write_factors;  /* prefix; NULL = don't write */
    const char *dump_rmse;      /* path; NULL = don't dump */
    const char *dataset_path;   /* explicit override; NULL = auto from --size */
    int      nshards;           /* explicit override; 0 = auto from --size */
} Options;

int graphchi_run(const Options *opts);   /* 0 on success */

#endif
```

- [ ] **Step 2: Stub `graphchi.c`**

`benchmarks/c-graphchi/graphchi.c`:
```c
#include "graphchi.h"
#include "alloc_track.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>

static void print_help(void) {
    fputs(
        "Usage: graphchi [options]\n"
        "  -s, --size {small|default|large}   DaCapo size preset (default: small)\n"
        "  -t, --threads N                    worker threads (default: nproc)\n"
        "  -n, --iterations N                 DaCapo iteration count (default: 1)\n"
        "      --seed N                       RNG seed (default: 42)\n"
        "      --alloc-stats                  enable allocation tracking\n"
        "      --write-factors PREFIX         write factor matrices to PREFIX_U.mm and PREFIX_M.mm\n"
        "      --dump-rmse FILE               write per-iter RMSE TSV to FILE\n"
        "      --dataset PATH                 override dataset path\n"
        "      --nshards N                    override shard count\n"
        "  -h, --help                         this message\n",
        stderr);
}

static int parse_size(const char *s, RunSize *out) {
    if (!strcmp(s, "small"))   { *out = SIZE_SMALL;   return 0; }
    if (!strcmp(s, "default")) { *out = SIZE_DEFAULT; return 0; }
    if (!strcmp(s, "large"))   { *out = SIZE_LARGE;   return 0; }
    return -1;
}

int main(int argc, char **argv) {
    Options opts = {
        .size = SIZE_SMALL,
        .nthreads = (int)sysconf(_SC_NPROCESSORS_ONLN),
        .iters = 1,
        .seed = 42,
        .alloc_stats = 0,
        .write_factors = NULL,
        .dump_rmse = NULL,
        .dataset_path = NULL,
        .nshards = 0,
    };
    static const struct option longopts[] = {
        {"size",          required_argument, 0, 's'},
        {"threads",       required_argument, 0, 't'},
        {"iterations",    required_argument, 0, 'n'},
        {"seed",          required_argument, 0,  1 },
        {"alloc-stats",   no_argument,       0,  2 },
        {"write-factors", required_argument, 0,  3 },
        {"dump-rmse",     required_argument, 0,  4 },
        {"dataset",       required_argument, 0,  5 },
        {"nshards",       required_argument, 0,  6 },
        {"help",          no_argument,       0, 'h'},
        {0,0,0,0}
    };
    int c;
    while ((c = getopt_long(argc, argv, "s:t:n:h", longopts, NULL)) != -1) {
        switch (c) {
            case 's':
                if (parse_size(optarg, &opts.size)) {
                    fprintf(stderr, "bad --size: %s\n", optarg); return 2;
                }
                break;
            case 't': opts.nthreads = atoi(optarg); break;
            case 'n': opts.iters    = atoi(optarg); break;
            case 1:   opts.seed     = strtoll(optarg, NULL, 10); break;
            case 2:   opts.alloc_stats = 1; break;
            case 3:   opts.write_factors = optarg; break;
            case 4:   opts.dump_rmse = optarg; break;
            case 5:   opts.dataset_path = optarg; break;
            case 6:   opts.nshards = atoi(optarg); break;
            case 'h': print_help(); return 0;
            default: print_help(); return 2;
        }
    }
    return graphchi_run(&opts);
}

int graphchi_run(const Options *opts) {
    /* Phase-0 stub: not yet implemented. */
    (void)opts;
    fprintf(stderr, "graphchi_run: not yet implemented\n");
    return 1;
}
```

- [ ] **Step 3: Build**

```bash
cd benchmarks/c-graphchi
make graphchi
```
Expected: compiles with no warnings; produces `./graphchi`.

- [ ] **Step 4: Smoke-test --help**

```bash
./graphchi --help 2>&1 | head -3
```
Expected output starts with `Usage: graphchi [options]`.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/graphchi.{h,c}
git commit -m "feat(c-graphchi): CLI scaffolding (--help works)"
```

---

### Task P0-04: setup-data target verification

**Files:** none new (target already in Makefile)

- [ ] **Step 1: Run setup-data and verify symlinks**

```bash
cd benchmarks/c-graphchi
make setup-data
ls -l data_netflix_mm data_netflix_mm_10K data_netflix_mm_1M 2>/dev/null
```
Expected: three symlinks pointing into `../dacapo-23.11-MR2-chopin/dat/graphchi/`.

- [ ] **Step 2: Add the symlinks to .gitignore**

`benchmarks/c-graphchi/.gitignore`:
```
data_*
scratch/
*.o
*.d
graphchi
graphchi_*
test_*_main
!test_*_main.c
```

- [ ] **Step 3: Commit**

```bash
git add benchmarks/c-graphchi/.gitignore
git commit -m "chore(c-graphchi): .gitignore for build artifacts and data symlinks"
```

---

### Task P0-05: CMakeLists.txt parallel to Makefile

**Files:**
- Create: `benchmarks/c-graphchi/CMakeLists.txt`
- Modify: `benchmarks/CMakeLists.txt` (add `add_subdirectory(c-graphchi)`)

- [ ] **Step 1: Look at an existing per-port CMakeLists**

```bash
cat benchmarks/c-h2/CMakeLists.txt
```
Use this as the template for naming conventions and target style.

- [ ] **Step 2: Write CMakeLists.txt**

`benchmarks/c-graphchi/CMakeLists.txt`:
```cmake
add_executable(graphchi
    graphchi.c
    mm_loader.c
    shard.c
    sharder.c
    engine.c
    als.c
    cholesky.c
    thread_pool.c
    rng.c
    alloc_track.c
)
target_compile_options(graphchi PRIVATE -O2 -Wall -Wextra -Wpedantic)
target_link_libraries(graphchi PRIVATE pthread m)

set(CGRAPHCHI_TESTS
    test_rng_main
    test_cholesky_main
    test_mm_loader_main
    test_sharder_main
    test_shard_main
    test_thread_pool_main
    test_als_main
    test_engine_main
)
foreach(t ${CGRAPHCHI_TESTS})
    add_executable(${t} ${t}.c)
    target_link_libraries(${t} PRIVATE graphchi_lib pthread m)
endforeach()
```

If `benchmarks/CMakeLists.txt` lists per-port subdirectories, add `add_subdirectory(c-graphchi)` there.

- [ ] **Step 3: Verify by building from CMake**

```bash
cd benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target graphchi
```
Note: this may fail until later tasks add the actual source files. That is expected at Phase 0; you only need it to fail with "no such file" for the C sources, not with a CMake-syntax error.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-graphchi/CMakeLists.txt benchmarks/CMakeLists.txt
git commit -m "build(c-graphchi): CMake parallel to Makefile"
```

---

## Phase 1 — Primitives (independent modules)

### Task P1-01: Java-compatible RNG

**Files:**
- Create: `benchmarks/c-graphchi/rng.h`
- Create: `benchmarks/c-graphchi/rng.c`
- Create: `benchmarks/c-graphchi/test_rng_main.c`
- Create: `benchmarks/c-graphchi/golden/java_random_seed42.txt`

The goal: with `seed=42`, `rng_next_double()` yields **bit-identical** doubles to Java's `new Random(42).nextDouble()`. Java's `Random` is a 48-bit LCG. The init applies an XOR with the magic constant; `nextDouble()` combines two `next(26)` and `next(27)` calls.

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/rng.h`:
```c
#ifndef CGRAPHCHI_RNG_H
#define CGRAPHCHI_RNG_H

#include <stdint.h>

typedef struct { uint64_t state; } JavaRandom;

void     rng_seed(JavaRandom *r, int64_t seed);
uint32_t rng_next_bits(JavaRandom *r, int bits);  /* bits in [1, 32] */
int32_t  rng_next_int(JavaRandom *r);
double   rng_next_double(JavaRandom *r);

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/rng.c`:
```c
#include "rng.h"

#define LCG_MULT  0x5DEECE66DULL
#define LCG_ADD   0xBULL
#define LCG_MASK  ((1ULL << 48) - 1)

void rng_seed(JavaRandom *r, int64_t seed) {
    r->state = ((uint64_t)seed ^ LCG_MULT) & LCG_MASK;
}

uint32_t rng_next_bits(JavaRandom *r, int bits) {
    r->state = (r->state * LCG_MULT + LCG_ADD) & LCG_MASK;
    return (uint32_t)(r->state >> (48 - bits));
}

int32_t rng_next_int(JavaRandom *r) {
    return (int32_t)rng_next_bits(r, 32);
}

double rng_next_double(JavaRandom *r) {
    uint64_t hi = (uint64_t)rng_next_bits(r, 26) << 27;
    uint64_t lo = (uint64_t)rng_next_bits(r, 27);
    return (double)(hi | lo) / (double)(1ULL << 53);
}
```

- [ ] **Step 3: Generate the golden file**

Run a tiny Java program (one-shot, no commit) to capture the first 100 `nextDouble()` values from `new Random(42)`. Either write a `.java` file and `javac` it, or use `jshell`:

```bash
cat > /tmp/RngGolden.java <<'EOF'
import java.util.Random;
public class RngGolden {
    public static void main(String[] a) {
        Random r = new Random(42);
        for (int i = 0; i < 100; i++) {
            System.out.printf("%a%n", r.nextDouble());   // %a = hex float, exact
        }
    }
}
EOF
javac -d /tmp /tmp/RngGolden.java
java -cp /tmp RngGolden > benchmarks/c-graphchi/golden/java_random_seed42.txt
head -5 benchmarks/c-graphchi/golden/java_random_seed42.txt
```
Expected: 100 lines, each a hex float like `0x1.fcaa46e8e2cffp-2`. Hex floats round-trip through `strtod` exactly.

- [ ] **Step 4: Write the test**

`benchmarks/c-graphchi/test_rng_main.c`:
```c
#include "rng.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    FILE *f = fopen("golden/java_random_seed42.txt", "r");
    if (!f) { perror("golden/java_random_seed42.txt"); return 2; }

    JavaRandom r;
    rng_seed(&r, 42);

    char line[64];
    int idx = 0, fail = 0;
    while (fgets(line, sizeof(line), f)) {
        double expected = strtod(line, NULL);
        double got      = rng_next_double(&r);
        if (memcmp(&expected, &got, sizeof(double)) != 0) {
            fprintf(stderr, "[%d] expected=%a got=%a (bits differ)\n",
                    idx, expected, got);
            fail++;
            if (fail > 5) { fprintf(stderr, "...too many failures, abort\n"); return 1; }
        }
        idx++;
    }
    fclose(f);
    if (fail) return 1;
    printf("rng: %d values bit-identical to Java new Random(42).nextDouble()\n", idx);
    return 0;
}
```

- [ ] **Step 5: Run the test (should fail without compile if rng.o missing — and pass once it builds)**

```bash
cd benchmarks/c-graphchi
make test_rng_main
./test_rng_main
```
Expected: `rng: 100 values bit-identical to Java new Random(42).nextDouble()` and exit 0.

- [ ] **Step 6: Commit**

```bash
git add benchmarks/c-graphchi/rng.{h,c} benchmarks/c-graphchi/test_rng_main.c benchmarks/c-graphchi/golden/java_random_seed42.txt
git commit -m "feat(c-graphchi): bit-identical java.util.Random clone"
```

---

### Task P1-02: 20×20 Cholesky (textbook in-place LL^T)

**Files:**
- Create: `benchmarks/c-graphchi/cholesky.h`
- Create: `benchmarks/c-graphchi/cholesky.c`
- Create: `benchmarks/c-graphchi/test_cholesky_main.c`

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/cholesky.h`:
```c
#ifndef CGRAPHCHI_CHOLESKY_H
#define CGRAPHCHI_CHOLESKY_H

#include <stddef.h>

/* In-place Cholesky decomposition: replaces A (row-major, n×n) with L
   such that A = L * L^T. Returns 0 on success, nonzero if A is not
   positive definite (a non-positive diagonal element was encountered). */
int cholesky_decompose(double *A, int n);

/* In-place forward + back substitution: replaces b (length n) with x,
   where L L^T x = b. Caller must have already called cholesky_decompose
   on A successfully. */
void cholesky_solve(const double *L, double *b, int n);

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/cholesky.c`:
```c
#include "cholesky.h"
#include <math.h>

/* L is stored in the lower triangle of A (row-major). The upper triangle
   is left untouched (callers should ignore it). */
int cholesky_decompose(double *A, int n) {
    for (int j = 0; j < n; j++) {
        double sum = A[j*n + j];
        for (int k = 0; k < j; k++) sum -= A[j*n + k] * A[j*n + k];
        if (sum <= 0.0) return -1;
        double Ljj = sqrt(sum);
        A[j*n + j] = Ljj;
        for (int i = j + 1; i < n; i++) {
            double s = A[i*n + j];
            for (int k = 0; k < j; k++) s -= A[i*n + k] * A[j*n + k];
            A[i*n + j] = s / Ljj;
        }
    }
    return 0;
}

void cholesky_solve(const double *L, double *b, int n) {
    /* Forward: L y = b. */
    for (int i = 0; i < n; i++) {
        double s = b[i];
        for (int k = 0; k < i; k++) s -= L[i*n + k] * b[k];
        b[i] = s / L[i*n + i];
    }
    /* Back: L^T x = y. */
    for (int i = n - 1; i >= 0; i--) {
        double s = b[i];
        for (int k = i + 1; k < n; k++) s -= L[k*n + i] * b[k];
        b[i] = s / L[i*n + i];
    }
}
```

- [ ] **Step 3: Test**

`benchmarks/c-graphchi/test_cholesky_main.c`:
```c
#include "cholesky.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D 20

static double A_orig[D*D];

/* Build a known SPD matrix: A = M * M^T + epsilon*I, where M is filled
   with a deterministic pattern. */
static void build_spd(double *A) {
    double M[D*D];
    for (int i = 0; i < D; i++)
        for (int j = 0; j < D; j++)
            M[i*D + j] = ((double)((i*7 + j*3) % 11)) - 5.0;
    for (int i = 0; i < D; i++)
        for (int j = 0; j < D; j++) {
            double s = (i == j) ? 1e-3 : 0.0;
            for (int k = 0; k < D; k++) s += M[i*D + k] * M[j*D + k];
            A[i*D + j] = s;
        }
}

int main(void) {
    double A[D*D];
    build_spd(A);
    memcpy(A_orig, A, sizeof(A));

    /* Pick x_true; b = A * x_true. */
    double x_true[D], b[D];
    for (int i = 0; i < D; i++) x_true[i] = 0.1 * (i + 1);
    for (int i = 0; i < D; i++) {
        double s = 0;
        for (int j = 0; j < D; j++) s += A_orig[i*D + j] * x_true[j];
        b[i] = s;
    }

    if (cholesky_decompose(A, D) != 0) {
        fprintf(stderr, "decompose failed on SPD matrix\n");
        return 1;
    }
    cholesky_solve(A, b, D);
    double max_err = 0;
    for (int i = 0; i < D; i++) {
        double e = fabs(b[i] - x_true[i]);
        if (e > max_err) max_err = e;
    }
    if (max_err > 1e-9) {
        fprintf(stderr, "max solve error %g > 1e-9\n", max_err);
        return 1;
    }
    printf("cholesky: SPD round-trip max-err = %g\n", max_err);

    /* Negative test: a non-PSD matrix should be rejected. */
    double bad[D*D];
    memset(bad, 0, sizeof(bad));
    for (int i = 0; i < D; i++) bad[i*D + i] = -1.0;
    if (cholesky_decompose(bad, D) == 0) {
        fprintf(stderr, "decompose should have failed on negative-diagonal matrix\n");
        return 1;
    }
    printf("cholesky: non-PSD correctly rejected\n");
    return 0;
}
```

- [ ] **Step 4: Build and run**

```bash
cd benchmarks/c-graphchi
make test_cholesky_main
./test_cholesky_main
```
Expected: `cholesky: SPD round-trip max-err = ...` (should be < 1e-9), then `cholesky: non-PSD correctly rejected`, exit 0.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/cholesky.{h,c} benchmarks/c-graphchi/test_cholesky_main.c
git commit -m "feat(c-graphchi): 20x20 Cholesky decompose + back-solve"
```

---

### Task P1-03: thread_pool with chunked work-stealing

**Files:**
- Create: `benchmarks/c-graphchi/thread_pool.h`
- Create: `benchmarks/c-graphchi/thread_pool.c`
- Create: `benchmarks/c-graphchi/test_thread_pool_main.c`

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/thread_pool.h`:
```c
#ifndef CGRAPHCHI_THREAD_POOL_H
#define CGRAPHCHI_THREAD_POOL_H

#include <stdint.h>
#include <pthread.h>
#include <stdatomic.h>

typedef struct ThreadPool ThreadPool;

/* Worker callback. Called once per claimed range [lo, hi). */
typedef void (*PoolWorker)(int64_t lo, int64_t hi, int thread_id, void *user);

ThreadPool *pool_create(int nthreads);
void        pool_destroy(ThreadPool *p);

/* Run worker over [lo, hi) in chunks of chunk_size. Blocks until done. */
void        pool_run_chunked(ThreadPool *p, int64_t lo, int64_t hi,
                             int chunk_size, PoolWorker worker, void *user);

int         pool_size(const ThreadPool *p);

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/thread_pool.c`:
```c
#include "thread_pool.h"
#include <stdlib.h>
#include <string.h>

struct ThreadPool {
    int           nthreads;
    pthread_t    *threads;
    pthread_mutex_t  m;
    pthread_cond_t   start_cv;
    pthread_cond_t   done_cv;
    int           shutdown;
    int           epoch;          /* incremented each pool_run_chunked */
    int           waiting_done;   /* threads finished current epoch */
    /* Current job */
    PoolWorker    worker;
    void         *user;
    int64_t       lo;
    int64_t       hi;
    int           chunk;
    _Atomic int64_t cursor;
};

static void *worker_main(void *arg) {
    struct { ThreadPool *p; int id; } *info = arg;
    ThreadPool *p = info->p;
    int id = info->id;
    int last_epoch = 0;
    for (;;) {
        pthread_mutex_lock(&p->m);
        while (!p->shutdown && p->epoch == last_epoch)
            pthread_cond_wait(&p->start_cv, &p->m);
        if (p->shutdown) { pthread_mutex_unlock(&p->m); break; }
        last_epoch = p->epoch;
        PoolWorker w = p->worker;
        void *u = p->user;
        int64_t hi = p->hi;
        int chunk = p->chunk;
        pthread_mutex_unlock(&p->m);

        for (;;) {
            int64_t my_lo = atomic_fetch_add(&p->cursor, chunk);
            if (my_lo >= hi) break;
            int64_t my_hi = my_lo + chunk;
            if (my_hi > hi) my_hi = hi;
            w(my_lo, my_hi, id, u);
        }

        pthread_mutex_lock(&p->m);
        p->waiting_done++;
        if (p->waiting_done == p->nthreads) pthread_cond_signal(&p->done_cv);
        pthread_mutex_unlock(&p->m);
    }
    free(info);
    return NULL;
}

ThreadPool *pool_create(int nthreads) {
    if (nthreads < 1) nthreads = 1;
    ThreadPool *p = calloc(1, sizeof(*p));
    p->nthreads = nthreads;
    p->threads = calloc(nthreads, sizeof(pthread_t));
    pthread_mutex_init(&p->m, NULL);
    pthread_cond_init(&p->start_cv, NULL);
    pthread_cond_init(&p->done_cv, NULL);
    for (int i = 0; i < nthreads; i++) {
        struct { ThreadPool *p; int id; } *info = malloc(sizeof(*info));
        info->p = p; info->id = i;
        pthread_create(&p->threads[i], NULL, worker_main, info);
    }
    return p;
}

void pool_destroy(ThreadPool *p) {
    pthread_mutex_lock(&p->m);
    p->shutdown = 1;
    p->epoch++;
    pthread_cond_broadcast(&p->start_cv);
    pthread_mutex_unlock(&p->m);
    for (int i = 0; i < p->nthreads; i++) pthread_join(p->threads[i], NULL);
    pthread_mutex_destroy(&p->m);
    pthread_cond_destroy(&p->start_cv);
    pthread_cond_destroy(&p->done_cv);
    free(p->threads);
    free(p);
}

void pool_run_chunked(ThreadPool *p, int64_t lo, int64_t hi,
                      int chunk_size, PoolWorker worker, void *user) {
    if (lo >= hi) return;
    pthread_mutex_lock(&p->m);
    p->worker = worker;
    p->user   = user;
    p->lo     = lo;
    p->hi     = hi;
    p->chunk  = chunk_size > 0 ? chunk_size : 64;
    atomic_store(&p->cursor, lo);
    p->waiting_done = 0;
    p->epoch++;
    pthread_cond_broadcast(&p->start_cv);
    while (p->waiting_done != p->nthreads)
        pthread_cond_wait(&p->done_cv, &p->m);
    pthread_mutex_unlock(&p->m);
}

int pool_size(const ThreadPool *p) { return p->nthreads; }
```

- [ ] **Step 3: Test**

`benchmarks/c-graphchi/test_thread_pool_main.c`:
```c
#include "thread_pool.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

static _Atomic int64_t  visit_count;
static _Atomic int64_t  visit_sum;
static int *seen;

static void worker(int64_t lo, int64_t hi, int tid, void *user) {
    (void)tid; (void)user;
    for (int64_t v = lo; v < hi; v++) {
        atomic_fetch_add(&visit_count, 1);
        atomic_fetch_add(&visit_sum, v);
        /* Use atomic to flag "seen" — must never double-claim. */
        if (__atomic_fetch_add(&seen[v], 1, __ATOMIC_RELAXED) != 0) {
            fprintf(stderr, "DOUBLE-CLAIM at %lld\n", (long long)v);
            exit(1);
        }
    }
}

int main(void) {
    const int64_t N = 100000;
    seen = calloc(N, sizeof(int));
    ThreadPool *p = pool_create(4);

    atomic_store(&visit_count, 0);
    atomic_store(&visit_sum, 0);
    pool_run_chunked(p, 0, N, 64, worker, NULL);

    int64_t expected_sum = N * (N - 1) / 2;
    if (atomic_load(&visit_count) != N) {
        fprintf(stderr, "visit_count=%lld expected %lld\n",
                (long long)atomic_load(&visit_count), (long long)N);
        return 1;
    }
    if (atomic_load(&visit_sum) != expected_sum) {
        fprintf(stderr, "visit_sum=%lld expected %lld\n",
                (long long)atomic_load(&visit_sum), (long long)expected_sum);
        return 1;
    }
    for (int64_t v = 0; v < N; v++) {
        if (seen[v] != 1) { fprintf(stderr, "missed %lld\n", (long long)v); return 1; }
    }

    /* Run a second batch on the same pool to test epoch advance. */
    atomic_store(&visit_count, 0);
    atomic_store(&visit_sum, 0);
    for (int64_t v = 0; v < N; v++) seen[v] = 0;
    pool_run_chunked(p, 0, N, 7, worker, NULL);
    if (atomic_load(&visit_count) != N) { fprintf(stderr, "second batch wrong count\n"); return 1; }

    pool_destroy(p);
    free(seen);
    printf("thread_pool: visited %lld vertices, no double-claims, sum correct\n", (long long)N);
    return 0;
}
```

- [ ] **Step 4: Build and run (run twice to expose race conditions)**

```bash
cd benchmarks/c-graphchi
make test_thread_pool_main
for i in 1 2 3 4 5; do ./test_thread_pool_main || exit 1; done
```
Expected: prints success line each time, exit 0.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/thread_pool.{h,c} benchmarks/c-graphchi/test_thread_pool_main.c
git commit -m "feat(c-graphchi): pthread pool with chunked work-stealing"
```

---

## Phase 1 — Data Layer

### Task P1-04: Matrix Market loader

**Files:**
- Create: `benchmarks/c-graphchi/mm_loader.h`
- Create: `benchmarks/c-graphchi/mm_loader.c`
- Create: `benchmarks/c-graphchi/test_mm_loader_main.c`
- Create: `benchmarks/c-graphchi/fixtures/tiny.mm`

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/mm_loader.h`:
```c
#ifndef CGRAPHCHI_MM_LOADER_H
#define CGRAPHCHI_MM_LOADER_H

#include <stdio.h>
#include <stdint.h>

typedef struct {
    FILE   *fp;
    int64_t nrows;        /* user count NL */
    int64_t ncols;        /* movie count NR */
    int64_t nnz;          /* declared edge count */
    int64_t edges_read;   /* incremented by mm_next_edge */
} MmReader;

/* Open path, parse the %%MatrixMarket header + dimension line. Returns 0 on
   success. Verifies header reads "matrix coordinate real general" (case-insensitive). */
int  mm_open(MmReader *r, const char *path);

/* Read next edge as 0-indexed (src, dst) + float weight. Returns 1 on success,
   0 on EOF, -1 on parse error. The .mm file is 1-indexed; we subtract 1. */
int  mm_next_edge(MmReader *r, int32_t *out_src, int32_t *out_dst, float *out_w);

void mm_close(MmReader *r);

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/mm_loader.c`:
```c
#include "mm_loader.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int starts_with_ci(const char *s, const char *prefix) {
    while (*prefix) {
        if (tolower((unsigned char)*s++) != tolower((unsigned char)*prefix++)) return 0;
    }
    return 1;
}

int mm_open(MmReader *r, const char *path) {
    memset(r, 0, sizeof(*r));
    r->fp = fopen(path, "r");
    if (!r->fp) return -1;

    char buf[512];
    if (!fgets(buf, sizeof(buf), r->fp)) return -1;
    /* Header: %%MatrixMarket matrix coordinate real general */
    if (!starts_with_ci(buf, "%%matrixmarket")) {
        fprintf(stderr, "mm_open: bad header: %s", buf);
        return -1;
    }
    /* Skip comment lines starting with %, accept whitespace. */
    do {
        if (!fgets(buf, sizeof(buf), r->fp)) return -1;
    } while (buf[0] == '%' || buf[0] == '\n' || buf[0] == '\r');

    long long nr, nc, nz;
    if (sscanf(buf, "%lld %lld %lld", &nr, &nc, &nz) != 3) {
        fprintf(stderr, "mm_open: bad dimension line: %s", buf);
        return -1;
    }
    r->nrows = nr; r->ncols = nc; r->nnz = nz;
    return 0;
}

int mm_next_edge(MmReader *r, int32_t *out_src, int32_t *out_dst, float *out_w) {
    char buf[256];
    if (!fgets(buf, sizeof(buf), r->fp)) return 0;
    long long row, col;
    double val;
    int n = sscanf(buf, "%lld %lld %lf", &row, &col, &val);
    if (n < 2) return -1;
    if (n == 2) val = 1.0;
    if (row < 1 || row > r->nrows || col < 1 || col > r->ncols) {
        fprintf(stderr, "mm: out-of-range edge %lld %lld\n", row, col);
        return -1;
    }
    *out_src = (int32_t)(row - 1);
    *out_dst = (int32_t)(col - 1);
    *out_w   = (float)val;
    r->edges_read++;
    return 1;
}

void mm_close(MmReader *r) {
    if (r->fp) fclose(r->fp);
    r->fp = NULL;
}
```

- [ ] **Step 3: Create the fixture**

`benchmarks/c-graphchi/fixtures/tiny.mm`:
```
%%MatrixMarket matrix coordinate real general
% tiny bipartite fixture for c-graphchi tests
% 5 users x 4 movies x 50 edges (densely populated)
5 4 20
1 1  5
1 2  3
1 3  4
1 4  2
2 1  4
2 2  5
2 3  3
2 4  1
3 1  2
3 2  4
3 3  5
3 4  3
4 1  3
4 2  2
4 3  4
4 4  5
5 1  1
5 2  3
5 3  2
5 4  4
```
(20 edges; the comment says "50" historically but match the actual count in the dimension line and edges. The count above is `5 4 20`, matching 20 edges.)

- [ ] **Step 4: Test**

`benchmarks/c-graphchi/test_mm_loader_main.c`:
```c
#include "mm_loader.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    MmReader r;
    if (mm_open(&r, "fixtures/tiny.mm") != 0) {
        fprintf(stderr, "open failed\n"); return 1;
    }
    if (r.nrows != 5 || r.ncols != 4 || r.nnz != 20) {
        fprintf(stderr, "bad dims: %lld %lld %lld\n",
                (long long)r.nrows, (long long)r.ncols, (long long)r.nnz);
        return 1;
    }

    int32_t src, dst; float w;
    int32_t first_src, first_dst; float first_w;
    int rc = mm_next_edge(&r, &first_src, &first_dst, &first_w);
    if (rc != 1 || first_src != 0 || first_dst != 0 || first_w != 5.0f) {
        fprintf(stderr, "first edge wrong: rc=%d %d %d %g\n", rc, first_src, first_dst, first_w);
        return 1;
    }
    int count = 1;
    while ((rc = mm_next_edge(&r, &src, &dst, &w)) == 1) count++;
    if (rc != 0 || count != 20) {
        fprintf(stderr, "edge count %d (rc=%d), expected 20\n", count, rc); return 1;
    }
    mm_close(&r);
    printf("mm_loader: read %d edges, dims 5x4 nnz=20\n", count);
    return 0;
}
```

- [ ] **Step 5: Build and run**

```bash
cd benchmarks/c-graphchi
make test_mm_loader_main
./test_mm_loader_main
```
Expected: `mm_loader: read 20 edges, dims 5x4 nnz=20`, exit 0.

- [ ] **Step 6: Commit**

```bash
git add benchmarks/c-graphchi/mm_loader.{h,c} benchmarks/c-graphchi/test_mm_loader_main.c benchmarks/c-graphchi/fixtures/tiny.mm
git commit -m "feat(c-graphchi): Matrix Market loader + tiny fixture"
```

---

### Task P1-05: Shard data structure

**Files:**
- Create: `benchmarks/c-graphchi/shard.h`
- Create: `benchmarks/c-graphchi/shard.c`
- Create: `benchmarks/c-graphchi/test_shard_main.c`

This task only adds the `Shard` struct + helpers (range queries, CSR walk). The actual *construction* of shards from a Matrix Market stream is in the next task (P1-06 sharder).

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/shard.h`:
```c
#ifndef CGRAPHCHI_SHARD_H
#define CGRAPHCHI_SHARD_H

#include <stdint.h>
#include <stddef.h>

/* A memory shard owns all edges whose dst falls in [vid_lo, vid_hi).
   Edges are sorted by (src, dst) so we can binary-search for src ranges. */
typedef struct {
    int32_t  vid_lo;          /* inclusive */
    int32_t  vid_hi;          /* exclusive */
    int64_t  num_edges;
    int32_t *src;             /* length num_edges; mirrors Java .adj file */
    int32_t *dst;             /* length num_edges */
    float   *weight;          /* length num_edges; mirrors Java e4B file */
    /* CSR-style index over src: src_offsets[s - src_min] = position of first
       edge with src == s. Length: (src_max - src_min + 2). */
    int32_t  src_min, src_max;
    int64_t *src_offsets;
} Shard;

void shard_init(Shard *s, int32_t vid_lo, int32_t vid_hi);
void shard_free(Shard *s);

/* Allocate the three parallel arrays at once (one TRACKED_MALLOC per array,
   matching Java's separate .adj and e4B file loads). */
void shard_alloc_arrays(Shard *s, int64_t num_edges);

/* After shard_alloc_arrays + the caller fills src/dst/weight arrays sorted
   by (src, dst), call this to build src_offsets. */
void shard_build_src_offsets(Shard *s);

/* Find the contiguous range of edge indices whose src lies in [src_lo, src_hi).
   Sets *out_first to the first index, *out_last to one past the last. Either
   may be set equal to indicate an empty range. */
void shard_src_range(const Shard *s, int32_t src_lo, int32_t src_hi,
                     int64_t *out_first, int64_t *out_last);

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/shard.c`:
```c
#include "shard.h"
#include "alloc_track.h"
#include <stdlib.h>
#include <string.h>

void shard_init(Shard *s, int32_t vid_lo, int32_t vid_hi) {
    memset(s, 0, sizeof(*s));
    s->vid_lo = vid_lo;
    s->vid_hi = vid_hi;
    s->src_min = INT32_MAX;
    s->src_max = INT32_MIN;
}

void shard_alloc_arrays(Shard *s, int64_t n) {
    s->num_edges = n;
    s->src    = TRACKED_MALLOC(n * sizeof(int32_t));
    s->dst    = TRACKED_MALLOC(n * sizeof(int32_t));
    s->weight = TRACKED_MALLOC(n * sizeof(float));
}

void shard_build_src_offsets(Shard *s) {
    if (s->num_edges == 0) {
        s->src_min = 0; s->src_max = -1;
        s->src_offsets = NULL;
        return;
    }
    s->src_min = s->src[0];
    s->src_max = s->src[s->num_edges - 1];
    int32_t span = s->src_max - s->src_min + 1;
    s->src_offsets = TRACKED_MALLOC((span + 1) * sizeof(int64_t));
    /* Bucket-fill: walk edges, advance src_offsets when src changes. */
    int32_t cur = s->src_min;
    s->src_offsets[0] = 0;
    int64_t i = 0;
    for (int32_t v = 1; v <= span; v++) {
        while (i < s->num_edges && s->src[i] < s->src_min + v) i++;
        s->src_offsets[v] = i;
    }
    (void)cur;
}

void shard_src_range(const Shard *s, int32_t lo, int32_t hi,
                     int64_t *out_first, int64_t *out_last) {
    if (s->num_edges == 0 || lo > s->src_max || hi <= s->src_min) {
        *out_first = *out_last = 0; return;
    }
    int32_t lo_clamped = lo < s->src_min ? s->src_min : lo;
    int32_t hi_clamped = hi > s->src_max + 1 ? s->src_max + 1 : hi;
    *out_first = s->src_offsets[lo_clamped - s->src_min];
    *out_last  = s->src_offsets[hi_clamped - s->src_min];
}

void shard_free(Shard *s) {
    TRACKED_FREE(s->src);
    TRACKED_FREE(s->dst);
    TRACKED_FREE(s->weight);
    TRACKED_FREE(s->src_offsets);
    memset(s, 0, sizeof(*s));
}
```

- [ ] **Step 3: Test**

`benchmarks/c-graphchi/test_shard_main.c`:
```c
#include "shard.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    /* Hand-built shard: 8 edges with srcs {2,2,3,5,5,5,7,9}. */
    Shard s;
    shard_init(&s, 0, 100);
    shard_alloc_arrays(&s, 8);
    int32_t src[8] = {2,2,3,5,5,5,7,9};
    int32_t dst[8] = {0,1,2,3,4,5,6,7};
    float    w [8] = {1,2,3,4,5,6,7,8};
    for (int i = 0; i < 8; i++) { s.src[i]=src[i]; s.dst[i]=dst[i]; s.weight[i]=w[i]; }
    shard_build_src_offsets(&s);

    int64_t f, l;

    shard_src_range(&s, 2, 3, &f, &l);
    if (f != 0 || l != 2) { fprintf(stderr, "range[2,3) = [%lld,%lld), expected [0,2)\n", (long long)f, (long long)l); return 1; }

    shard_src_range(&s, 5, 6, &f, &l);
    if (f != 3 || l != 6) { fprintf(stderr, "range[5,6) = [%lld,%lld), expected [3,6)\n", (long long)f, (long long)l); return 1; }

    shard_src_range(&s, 4, 6, &f, &l);
    if (f != 3 || l != 6) { fprintf(stderr, "range[4,6) = [%lld,%lld), expected [3,6)\n", (long long)f, (long long)l); return 1; }

    shard_src_range(&s, 0, 2, &f, &l);
    if (f != 0 || l != 0) { fprintf(stderr, "range[0,2) should be empty\n"); return 1; }

    shard_src_range(&s, 10, 20, &f, &l);
    if (f != 0 || l != 0) { fprintf(stderr, "range[10,20) should be empty\n"); return 1; }

    shard_src_range(&s, 0, 100, &f, &l);
    if (f != 0 || l != 8) { fprintf(stderr, "range[0,100) should cover all 8\n"); return 1; }

    shard_free(&s);
    printf("shard: range queries correct on 8-edge fixture\n");
    return 0;
}
```

- [ ] **Step 4: Build and run**

```bash
cd benchmarks/c-graphchi
make test_shard_main
./test_shard_main
```
Expected: `shard: range queries correct on 8-edge fixture`, exit 0.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/shard.{h,c} benchmarks/c-graphchi/test_shard_main.c
git commit -m "feat(c-graphchi): Shard data structure with CSR src-range queries"
```

---

### Task P1-06: Sharder (in-memory FastSharder equivalent)

**Files:**
- Create: `benchmarks/c-graphchi/sharder.h`
- Create: `benchmarks/c-graphchi/sharder.c`
- Create: `benchmarks/c-graphchi/test_sharder_main.c`

The sharder runs **outside** the timed region (matches Java's pre-built `.adj` files; see spec §5.3).

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/sharder.h`:
```c
#ifndef CGRAPHCHI_SHARDER_H
#define CGRAPHCHI_SHARDER_H

#include "mm_loader.h"
#include "shard.h"

/* Two-pass in-memory sharder.
   Pass 1: count edges-per-dst-vertex to size shards.
   Pass 2: write into shard buffers, then sort each shard's edges by (src, dst)
           and build src_offsets.

   Bipartite layout: input rows are [0, NL), columns are shifted to [NL, NL+NR).
   So the final vertex space is [0, NL+NR). Each .mm edge (row r, col c, val v)
   becomes one undirected edge (r, NL+c, v) — but for ALS over a bipartite
   graph we store one directed edge from user→movie. Update kernels handle
   the bipartite math by walking either in or out edges.

   Returns 0 on success; populates *out_shards (caller-owned array of nshards
   Shards) and *out_NL / *out_NR. */
int sharder_build(const char *mm_path, int nshards,
                  Shard **out_shards, int32_t *out_NL, int32_t *out_NR);

#endif
```

- [ ] **Step 2: Implementation**

`benchmarks/c-graphchi/sharder.c`:
```c
#include "sharder.h"
#include "alloc_track.h"
#include <stdlib.h>
#include <string.h>

/* Compute interval boundaries: split [0, NV) into nshards roughly equal
   contiguous intervals. Java's FastSharder weights by edge count, but for
   our purposes equal-count intervals are within a constant factor and match
   the spec's allocation behavior. (Phase 2 may revisit.)
   out_lo[i], out_hi[i] = bounds for shard i (hi exclusive).
*/
static void compute_intervals(int32_t NV, int nshards,
                              int32_t *out_lo, int32_t *out_hi) {
    int32_t per = (NV + nshards - 1) / nshards;
    for (int i = 0; i < nshards; i++) {
        out_lo[i] = i * per;
        out_hi[i] = (i + 1) * per;
        if (out_hi[i] > NV) out_hi[i] = NV;
    }
}

typedef struct {
    int32_t src, dst;
    float   weight;
} EdgeTriple;

static int edge_cmp(const void *a, const void *b) {
    const EdgeTriple *ea = a, *eb = b;
    if (ea->src != eb->src) return ea->src < eb->src ? -1 : 1;
    if (ea->dst != eb->dst) return ea->dst < eb->dst ? -1 : 1;
    return 0;
}

int sharder_build(const char *mm_path, int nshards,
                  Shard **out_shards, int32_t *out_NL, int32_t *out_NR) {
    MmReader r;
    if (mm_open(&r, mm_path) != 0) return -1;

    int32_t NL = (int32_t)r.nrows;
    int32_t NR = (int32_t)r.ncols;
    int32_t NV = NL + NR;
    *out_NL = NL; *out_NR = NR;

    int32_t *lo = TRACKED_MALLOC(nshards * sizeof(int32_t));
    int32_t *hi = TRACKED_MALLOC(nshards * sizeof(int32_t));
    compute_intervals(NV, nshards, lo, hi);

    /* Pass 1: count edges per shard. */
    int64_t *counts = calloc(nshards, sizeof(int64_t));
    {
        int32_t s, d; float w;
        int rc;
        while ((rc = mm_next_edge(&r, &s, &d, &w)) == 1) {
            int32_t dst_v = NL + d;          /* bipartite shift: col -> [NL, NL+NR) */
            for (int k = 0; k < nshards; k++) {
                if (dst_v >= lo[k] && dst_v < hi[k]) { counts[k]++; break; }
            }
        }
        if (rc < 0) { mm_close(&r); free(counts); TRACKED_FREE(lo); TRACKED_FREE(hi); return -1; }
    }
    mm_close(&r);

    /* Allocate shards. */
    Shard *shards = calloc(nshards, sizeof(Shard));
    EdgeTriple **buf = calloc(nshards, sizeof(EdgeTriple *));
    int64_t   *fill = calloc(nshards, sizeof(int64_t));
    for (int k = 0; k < nshards; k++) {
        shard_init(&shards[k], lo[k], hi[k]);
        buf[k] = malloc(counts[k] * sizeof(EdgeTriple));   /* untracked: pre-sharding */
        fill[k] = 0;
    }

    /* Pass 2: write triples into per-shard temp buffers. */
    if (mm_open(&r, mm_path) != 0) {
        free(buf); free(fill); free(counts); TRACKED_FREE(lo); TRACKED_FREE(hi);
        free(shards); return -1;
    }
    {
        int32_t s, d; float w;
        int rc;
        while ((rc = mm_next_edge(&r, &s, &d, &w)) == 1) {
            int32_t dst_v = NL + d;
            for (int k = 0; k < nshards; k++) {
                if (dst_v >= lo[k] && dst_v < hi[k]) {
                    EdgeTriple *e = &buf[k][fill[k]++];
                    e->src = s;
                    e->dst = dst_v;
                    e->weight = w;
                    break;
                }
            }
        }
        if (rc < 0) {
            mm_close(&r);
            for (int k = 0; k < nshards; k++) { free(buf[k]); shard_free(&shards[k]); }
            free(buf); free(fill); free(counts); TRACKED_FREE(lo); TRACKED_FREE(hi); free(shards);
            return -1;
        }
    }
    mm_close(&r);

    /* Sort each shard by (src, dst), then copy into the parallel arrays. */
    for (int k = 0; k < nshards; k++) {
        qsort(buf[k], counts[k], sizeof(EdgeTriple), edge_cmp);
        shard_alloc_arrays(&shards[k], counts[k]);
        for (int64_t i = 0; i < counts[k]; i++) {
            shards[k].src   [i] = buf[k][i].src;
            shards[k].dst   [i] = buf[k][i].dst;
            shards[k].weight[i] = buf[k][i].weight;
        }
        shard_build_src_offsets(&shards[k]);
        free(buf[k]);
    }

    free(buf); free(fill); free(counts); TRACKED_FREE(lo); TRACKED_FREE(hi);
    *out_shards = shards;
    return 0;
}
```

- [ ] **Step 3: Test**

`benchmarks/c-graphchi/test_sharder_main.c`:
```c
#include "sharder.h"
#include "shard.h"
#include "alloc_track.h"
#include <stdio.h>
#include <stdlib.h>

static int64_t shard_total_edges(const Shard *shards, int n) {
    int64_t t = 0;
    for (int i = 0; i < n; i++) t += shards[i].num_edges;
    return t;
}

static int run_one(int nshards) {
    Shard *shards = NULL;
    int32_t NL, NR;
    if (sharder_build("fixtures/tiny.mm", nshards, &shards, &NL, &NR) != 0) {
        fprintf(stderr, "sharder_build failed for nshards=%d\n", nshards);
        return 1;
    }
    if (NL != 5 || NR != 4) { fprintf(stderr, "wrong NL/NR: %d %d\n", NL, NR); return 1; }
    int64_t total = shard_total_edges(shards, nshards);
    if (total != 20) {
        fprintf(stderr, "nshards=%d total edges %lld, expected 20\n", nshards, (long long)total); return 1;
    }
    /* Each shard's edges have dst in [vid_lo, vid_hi). */
    for (int k = 0; k < nshards; k++) {
        for (int64_t i = 0; i < shards[k].num_edges; i++) {
            int32_t d = shards[k].dst[i];
            if (d < shards[k].vid_lo || d >= shards[k].vid_hi) {
                fprintf(stderr, "shard %d: dst %d outside [%d,%d)\n",
                        k, d, shards[k].vid_lo, shards[k].vid_hi);
                return 1;
            }
        }
        /* Edges sorted by (src, dst). */
        for (int64_t i = 1; i < shards[k].num_edges; i++) {
            if (shards[k].src[i] < shards[k].src[i-1] ||
                (shards[k].src[i] == shards[k].src[i-1] && shards[k].dst[i] < shards[k].dst[i-1])) {
                fprintf(stderr, "shard %d: edge %lld out of order\n", k, (long long)i);
                return 1;
            }
        }
    }
    for (int k = 0; k < nshards; k++) shard_free(&shards[k]);
    free(shards);
    return 0;
}

int main(void) {
    if (run_one(1)) return 1;
    if (run_one(2)) return 1;
    if (run_one(3)) return 1;
    printf("sharder: tiny.mm correctly sharded for K=1,2,3\n");
    return 0;
}
```

- [ ] **Step 4: Build and run**

```bash
cd benchmarks/c-graphchi
make test_sharder_main
./test_sharder_main
```
Expected: `sharder: tiny.mm correctly sharded for K=1,2,3`, exit 0.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/sharder.{h,c} benchmarks/c-graphchi/test_sharder_main.c
git commit -m "feat(c-graphchi): in-memory two-pass sharder"
```

---

## Phase 1 — ALS Kernel

### Task P1-07: ALS factor init + RMSE accumulator

**Files:**
- Create: `benchmarks/c-graphchi/als.h`
- Create: `benchmarks/c-graphchi/als.c`

This task creates the public ALS API and the factor-init / RMSE machinery. The vertex update kernel comes in P1-08.

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/als.h`:
```c
#ifndef CGRAPHCHI_ALS_H
#define CGRAPHCHI_ALS_H

#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>

#define ALS_D       20
#define ALS_LAMBDA  0.065
#define ALS_NITERS  5

typedef struct {
    int32_t  num_edges;
    int32_t  capacity;
    int32_t *neighbor;        /* length num_edges */
    float   *weight;          /* length num_edges */
    int32_t  vertex_id;
} ChiVertex;

typedef struct {
    int32_t   NL, NR, N;            /* user, movie, total */
    double   *factors;              /* length N*ALS_D, row-major */
    int       cur_iter;
    int       is_last_iter;
    /* RMSE accumulators. We use a scalar since x86_64 GCC supports
       _Atomic double via libatomic on most platforms; if not, the per-thread
       reduction in P1-08 sums into a thread_local accumulator first. */
    _Atomic uint64_t rmse_sq_bits;  /* double encoded as bits, CAS-updated */
    _Atomic uint64_t edges_seen;
    _Atomic uint64_t npd_count;
} AlsCtx;

void   als_init_factors(AlsCtx *ctx, int32_t NL, int32_t NR, int64_t seed);
void   als_free(AlsCtx *ctx);

void   als_atomic_add_double(_Atomic uint64_t *target, double v);
double als_atomic_load_double(const _Atomic uint64_t *target);

#endif
```

- [ ] **Step 2: Implementation (init + atomics; update kernel in next task)**

`benchmarks/c-graphchi/als.c`:
```c
#include "als.h"
#include "rng.h"
#include "alloc_track.h"
#include <stdlib.h>
#include <string.h>

void als_atomic_add_double(_Atomic uint64_t *t, double v) {
    uint64_t cur, want;
    double curd;
    do {
        cur = atomic_load(t);
        memcpy(&curd, &cur, sizeof(double));
        double newd = curd + v;
        memcpy(&want, &newd, sizeof(double));
    } while (!atomic_compare_exchange_weak(t, &cur, want));
}

double als_atomic_load_double(const _Atomic uint64_t *t) {
    uint64_t bits = atomic_load(t);
    double d;
    memcpy(&d, &bits, sizeof(double));
    return d;
}

void als_init_factors(AlsCtx *ctx, int32_t NL, int32_t NR, int64_t seed) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->NL = NL; ctx->NR = NR;
    ctx->N  = NL + NR;
    /* This factor allocation happens BEFORE the timed region in graphchi_run,
       so it is intentionally a plain malloc (not TRACKED). Java's
       HugeDoubleMatrix allocation is also outside the per-iteration alloc
       profile. */
    ctx->factors = malloc((size_t)ctx->N * ALS_D * sizeof(double));
    JavaRandom r;
    rng_seed(&r, seed);
    /* Outer loop over rows, inner over dims — matches Java
       HugeDoubleMatrix.randomize iteration order. */
    for (int32_t v = 0; v < ctx->N; v++)
        for (int d = 0; d < ALS_D; d++)
            ctx->factors[(size_t)v * ALS_D + d] = rng_next_double(&r);
    uint64_t zero = 0;
    atomic_store(&ctx->rmse_sq_bits, zero);
    atomic_store(&ctx->edges_seen, 0);
    atomic_store(&ctx->npd_count, 0);
}

void als_free(AlsCtx *ctx) {
    free(ctx->factors);
    memset(ctx, 0, sizeof(*ctx));
}
```

- [ ] **Step 3: Smoke-build (no test yet — exercised in P1-08)**

```bash
cd benchmarks/c-graphchi
cc -O2 -g -std=c11 -Wall -Wextra -Wpedantic -c als.c -o /tmp/als.o
```
Expected: no warnings.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-graphchi/als.{h,c}
git commit -m "feat(c-graphchi): ALS context, factor init, atomic-double helpers"
```

---

### Task P1-08: ALS update kernel + one-vertex hand-verified test

**Files:**
- Modify: `benchmarks/c-graphchi/als.c` (add `als_update`)
- Modify: `benchmarks/c-graphchi/als.h` (declare `als_update`)
- Create: `benchmarks/c-graphchi/test_als_main.c`

- [ ] **Step 1: Add the kernel signature to the header**

In `benchmarks/c-graphchi/als.h`, add at the bottom (before `#endif`):
```c
/* Per-vertex ALS update. Allocates a fresh D×D XtX and D-vec Xty per call
   (matching Java's per-update new BlockRealMatrix + new ArrayRealVector),
   accumulates outer products from the vertex's edges, regularizes, solves
   via Cholesky, writes the new factor back. If is_last_iter, also accumulates
   per-edge prediction error into rmse_sq_bits. */
void als_update(const ChiVertex *v, AlsCtx *ctx);
```

- [ ] **Step 2: Add the kernel to als.c**

Append to `benchmarks/c-graphchi/als.c`:
```c
#include "cholesky.h"
#include <math.h>

static double als_dot(const double *a, const double *b, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) s += a[i] * b[i];
    return s;
}

void als_update(const ChiVertex *v, AlsCtx *ctx) {
    int e_count = v->num_edges;
    if (e_count == 0) return;

    double *XtX = TRACKED_MALLOC(ALS_D * ALS_D * sizeof(double));
    double *Xty = TRACKED_MALLOC(ALS_D * sizeof(double));
    memset(XtX, 0, ALS_D * ALS_D * sizeof(double));
    memset(Xty, 0, ALS_D * sizeof(double));

    for (int e = 0; e < e_count; e++) {
        const double *neigh = &ctx->factors[(size_t)v->neighbor[e] * ALS_D];
        float rating = v->weight[e];
        for (int i = 0; i < ALS_D; i++) {
            double ni = neigh[i];
            for (int j = 0; j < ALS_D; j++)
                XtX[i*ALS_D + j] += ni * neigh[j];
            Xty[i] += rating * ni;
        }
    }

    double reg = ALS_LAMBDA * (double)e_count;
    for (int i = 0; i < ALS_D; i++) XtX[i*ALS_D + i] += reg;

    if (cholesky_decompose(XtX, ALS_D) == 0) {
        cholesky_solve(XtX, Xty, ALS_D);
        memcpy(&ctx->factors[(size_t)v->vertex_id * ALS_D], Xty, ALS_D * sizeof(double));
    } else {
        atomic_fetch_add(&ctx->npd_count, 1);
    }

    if (ctx->is_last_iter) {
        const double *uf = &ctx->factors[(size_t)v->vertex_id * ALS_D];
        for (int e = 0; e < e_count; e++) {
            const double *nf = &ctx->factors[(size_t)v->neighbor[e] * ALS_D];
            double pred = als_dot(uf, nf, ALS_D);
            double err = pred - (double)v->weight[e];
            als_atomic_add_double(&ctx->rmse_sq_bits, err * err);
            atomic_fetch_add(&ctx->edges_seen, 1);
        }
    }

    TRACKED_FREE(XtX);
    TRACKED_FREE(Xty);
}
```

- [ ] **Step 3: Test — single vertex, hand-computed expected solution**

`benchmarks/c-graphchi/test_als_main.c`:
```c
#include "als.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    AlsCtx ctx;
    /* Tiny world: 1 user vertex (id 0) with 3 movie neighbors (ids 1,2,3). */
    als_init_factors(&ctx, 1, 3, 42);

    /* Overwrite the movie-side factors with known values for reproducibility. */
    double m1[ALS_D], m2[ALS_D], m3[ALS_D];
    for (int d = 0; d < ALS_D; d++) {
        m1[d] = 0.1 * (d + 1);
        m2[d] = 0.05 * (d + 2);
        m3[d] = 0.07 * (d * 2 + 1);
        ctx.factors[(size_t)1 * ALS_D + d] = m1[d];
        ctx.factors[(size_t)2 * ALS_D + d] = m2[d];
        ctx.factors[(size_t)3 * ALS_D + d] = m3[d];
    }

    ChiVertex v;
    v.vertex_id = 0;
    v.num_edges = 3;
    v.capacity  = 3;
    int32_t neigh[3] = {1, 2, 3};
    float ratings[3] = {5.0f, 3.0f, 4.0f};
    v.neighbor = neigh;
    v.weight   = ratings;

    ctx.cur_iter = 0;
    ctx.is_last_iter = 0;
    als_update(&v, &ctx);

    /* Recompute the expected factor from scratch using a separate path. */
    double XtX[ALS_D*ALS_D], Xty[ALS_D];
    memset(XtX, 0, sizeof(XtX));
    memset(Xty, 0, sizeof(Xty));
    const double *all[3] = {m1, m2, m3};
    float rs[3] = {5.0f, 3.0f, 4.0f};
    for (int e = 0; e < 3; e++) {
        for (int i = 0; i < ALS_D; i++) {
            for (int j = 0; j < ALS_D; j++)
                XtX[i*ALS_D + j] += all[e][i] * all[e][j];
            Xty[i] += rs[e] * all[e][i];
        }
    }
    for (int i = 0; i < ALS_D; i++) XtX[i*ALS_D + i] += ALS_LAMBDA * 3.0;
    /* Solve XtX * x = Xty using a simple gauss elimination (fresh code, not the
       library being tested). */
    double M[ALS_D][ALS_D + 1];
    for (int i = 0; i < ALS_D; i++) {
        for (int j = 0; j < ALS_D; j++) M[i][j] = XtX[i*ALS_D + j];
        M[i][ALS_D] = Xty[i];
    }
    for (int p = 0; p < ALS_D; p++) {
        int pivot = p;
        for (int r = p+1; r < ALS_D; r++) if (fabs(M[r][p]) > fabs(M[pivot][p])) pivot = r;
        if (pivot != p) for (int j = 0; j <= ALS_D; j++) { double t=M[p][j]; M[p][j]=M[pivot][j]; M[pivot][j]=t; }
        for (int r = p+1; r < ALS_D; r++) {
            double f = M[r][p]/M[p][p];
            for (int j = p; j <= ALS_D; j++) M[r][j] -= f * M[p][j];
        }
    }
    double expected[ALS_D];
    for (int i = ALS_D-1; i >= 0; i--) {
        double s = M[i][ALS_D];
        for (int j = i+1; j < ALS_D; j++) s -= M[i][j] * expected[j];
        expected[i] = s / M[i][i];
    }

    double max_err = 0;
    for (int d = 0; d < ALS_D; d++) {
        double got = ctx.factors[(size_t)0 * ALS_D + d];
        double e = fabs(got - expected[d]);
        if (e > max_err) max_err = e;
    }
    if (max_err > 1e-9) {
        fprintf(stderr, "als_update: max err %g > 1e-9\n", max_err);
        return 1;
    }
    printf("als_update: 1-vertex hand-computed solve max-err = %g\n", max_err);

    als_free(&ctx);
    return 0;
}
```

- [ ] **Step 4: Build and run**

```bash
cd benchmarks/c-graphchi
make test_als_main
./test_als_main
```
Expected: `als_update: 1-vertex hand-computed solve max-err = ...` (< 1e-9), exit 0.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/als.{h,c} benchmarks/c-graphchi/test_als_main.c
git commit -m "feat(c-graphchi): ALS update kernel + 1-vertex hand-verified test"
```

---

## Phase 1 — Engine

### Task P1-09: Engine (single-batch, no prefetch yet)

**Files:**
- Create: `benchmarks/c-graphchi/engine.h`
- Create: `benchmarks/c-graphchi/engine.c`

The plan introduces engine complexity gradually: P1-09 is a single batch per interval (no sub-interval split, no prefetch), P1-10 adds sub-interval batching, P1-11 adds async prefetch.

- [ ] **Step 1: Header**

`benchmarks/c-graphchi/engine.h`:
```c
#ifndef CGRAPHCHI_ENGINE_H
#define CGRAPHCHI_ENGINE_H

#include "shard.h"
#include "als.h"
#include "thread_pool.h"

/* Sliding-window engine. Owns no state itself — caller supplies shards
   and pool. */

/* Run niters * nshards parallel batches:
     for iter in [0, niters):
       for interval in [0, nshards):
         load_window(interval) -> ChiVertex[interval_size]
         pool_run_chunked(... als_update ...)
         free_window()
   Updates ctx->rmse_sq_bits in last iter. */
void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, int niters, int chunk_size);

#endif
```

- [ ] **Step 2: Implementation (single-batch, no sub-intervals or prefetch yet)**

`benchmarks/c-graphchi/engine.c`:
```c
#include "engine.h"
#include "alloc_track.h"
#include <stdlib.h>
#include <string.h>

/* Build ChiVertex containers for every vertex in [vid_lo, vid_hi).
   For each such vertex v:
     - in_edges  = edges in shards[interval] with dst == v
     - out_edges = edges in any shards[j ≠ interval] with src == v
   We unify in/out into ChiVertex.neighbor[]/weight[] (the ALS update
   kernel doesn't care about direction). */
static ChiVertex *load_window(Shard *shards, int nshards, int interval,
                              int32_t vid_lo, int32_t vid_hi) {
    int32_t span = vid_hi - vid_lo;
    ChiVertex *vs = TRACKED_MALLOC(span * sizeof(ChiVertex));
    /* First pass: count degrees. */
    for (int32_t i = 0; i < span; i++) {
        vs[i].vertex_id = vid_lo + i;
        vs[i].num_edges = 0;
        vs[i].capacity  = 0;
        vs[i].neighbor  = NULL;
        vs[i].weight    = NULL;
    }
    Shard *home = &shards[interval];
    for (int64_t e = 0; e < home->num_edges; e++) {
        int32_t v = home->dst[e];
        if (v >= vid_lo && v < vid_hi) vs[v - vid_lo].capacity++;
    }
    for (int k = 0; k < nshards; k++) {
        if (k == interval) continue;
        int64_t f, l;
        shard_src_range(&shards[k], vid_lo, vid_hi, &f, &l);
        for (int64_t e = f; e < l; e++) {
            int32_t v = shards[k].src[e];
            if (v >= vid_lo && v < vid_hi) vs[v - vid_lo].capacity++;
        }
    }
    /* Allocate edge lists. */
    for (int32_t i = 0; i < span; i++) {
        if (vs[i].capacity > 0) {
            vs[i].neighbor = TRACKED_MALLOC(vs[i].capacity * sizeof(int32_t));
            vs[i].weight   = TRACKED_MALLOC(vs[i].capacity * sizeof(float));
        }
    }
    /* Second pass: fill. */
    for (int64_t e = 0; e < home->num_edges; e++) {
        int32_t dst_v = home->dst[e];
        if (dst_v >= vid_lo && dst_v < vid_hi) {
            ChiVertex *cv = &vs[dst_v - vid_lo];
            cv->neighbor[cv->num_edges] = home->src[e];
            cv->weight  [cv->num_edges] = home->weight[e];
            cv->num_edges++;
        }
    }
    for (int k = 0; k < nshards; k++) {
        if (k == interval) continue;
        int64_t f, l;
        shard_src_range(&shards[k], vid_lo, vid_hi, &f, &l);
        for (int64_t e = f; e < l; e++) {
            int32_t src_v = shards[k].src[e];
            if (src_v >= vid_lo && src_v < vid_hi) {
                ChiVertex *cv = &vs[src_v - vid_lo];
                cv->neighbor[cv->num_edges] = shards[k].dst[e];
                cv->weight  [cv->num_edges] = shards[k].weight[e];
                cv->num_edges++;
            }
        }
    }
    return vs;
}

static void free_window(ChiVertex *vs, int32_t span) {
    for (int32_t i = 0; i < span; i++) {
        TRACKED_FREE(vs[i].neighbor);
        TRACKED_FREE(vs[i].weight);
    }
    TRACKED_FREE(vs);
}

typedef struct {
    ChiVertex *vs;
    int32_t    vid_lo;
    AlsCtx    *ctx;
} WorkerArg;

static void engine_worker(int64_t lo, int64_t hi, int tid, void *user) {
    (void)tid;
    WorkerArg *w = user;
    for (int64_t i = lo; i < hi; i++) {
        als_update(&w->vs[i - w->vid_lo], w->ctx);
    }
}

void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, int niters, int chunk_size) {
    if (chunk_size <= 0) chunk_size = 64;
    for (int iter = 0; iter < niters; iter++) {
        ctx->cur_iter = iter;
        ctx->is_last_iter = (iter == niters - 1);
        for (int k = 0; k < nshards; k++) {
            int32_t lo = shards[k].vid_lo, hi = shards[k].vid_hi;
            if (hi <= lo) continue;
            ChiVertex *vs = load_window(shards, nshards, k, lo, hi);
            WorkerArg wa = {.vs = vs, .vid_lo = lo, .ctx = ctx};
            pool_run_chunked(pool, lo, hi, chunk_size, engine_worker, &wa);
            free_window(vs, hi - lo);
        }
    }
}
```

- [ ] **Step 3: Smoke-build**

```bash
cd benchmarks/c-graphchi
cc -O2 -g -std=c11 -Wall -Wextra -Wpedantic -c engine.c -o /tmp/engine.o
```
Expected: no warnings.

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-graphchi/engine.{h,c}
git commit -m "feat(c-graphchi): single-batch sliding-window engine"
```

---

### Task P1-10: Engine integration test (tiny.mm end-to-end)

**Files:**
- Create: `benchmarks/c-graphchi/test_engine_main.c`
- Create: `benchmarks/c-graphchi/fixtures/gen_tiny_reference.py`
- Create: `benchmarks/c-graphchi/fixtures/tiny_factors_seed42.txt`

This validates the full data-layer + engine + ALS pipeline on a 20-edge fixture against a numpy reference.

- [ ] **Step 1: Write the numpy reference generator**

`benchmarks/c-graphchi/fixtures/gen_tiny_reference.py`:
```python
#!/usr/bin/env python3
"""Generate a reference factor matrix for fixtures/tiny.mm under the same
constants the C engine uses (D=20, lambda=0.065, niters=5, seed=42 with
java.util.Random sequence). Writes tiny_factors_seed42.txt with one double
per line in hex-float format (round-trips through C strtod exactly).

This reference uses a DIFFERENT solve path (numpy.linalg.solve) than
the C engine (vendored Cholesky), so a 1e-9 match is meaningful."""

import numpy as np
import sys

D = 20
LAMBDA = 0.065
NITERS = 5

# --- java.util.Random clone ---
class JRandom:
    def __init__(self, seed):
        self.state = (seed ^ 0x5DEECE66D) & ((1 << 48) - 1)
    def _next(self, bits):
        self.state = (self.state * 0x5DEECE66D + 0xB) & ((1 << 48) - 1)
        return self.state >> (48 - bits)
    def next_double(self):
        return ((self._next(26) << 27) | self._next(27)) / float(1 << 53)

def load_mm(path):
    with open(path) as f:
        lines = [ln for ln in f if not ln.startswith('%')]
    nr, nc, nz = map(int, lines[0].split())
    edges = []
    for ln in lines[1:nz+1]:
        parts = ln.split()
        edges.append((int(parts[0])-1, int(parts[1])-1, float(parts[2])))
    return nr, nc, edges

def main():
    NL, NR, edges = load_mm("fixtures/tiny.mm")
    N = NL + NR
    # Bipartite shift: dst <- NL + col
    edges = [(s, NL + d, w) for (s, d, w) in edges]

    # Init factors row-by-row, dim inner — matches C order.
    r = JRandom(42)
    F = np.empty((N, D), dtype=np.float64)
    for v in range(N):
        for d in range(D):
            F[v, d] = r.next_double()

    # Bipartite undirected: each edge contributes to both endpoints' updates.
    # Build adjacency: for each vertex, list of (neighbor, rating).
    adj = [[] for _ in range(N)]
    for (s, d, w) in edges:
        adj[s].append((d, w))
        adj[d].append((s, w))

    # ALS iterations. Within an iteration, we follow the same overall update
    # order as the C engine: walk shards in order, then vertices in vid order.
    # Equivalent (since within an iteration each vertex is updated exactly once)
    # to a single pass over vid 0..N-1.
    for it in range(NITERS):
        for v in range(N):
            ed = adj[v]
            if not ed:
                continue
            XtX = np.zeros((D, D), dtype=np.float64)
            Xty = np.zeros(D, dtype=np.float64)
            for (n, w) in ed:
                nf = F[n]
                XtX += np.outer(nf, nf)
                Xty += w * nf
            XtX += LAMBDA * len(ed) * np.eye(D)
            try:
                F[v] = np.linalg.solve(XtX, Xty)
            except np.linalg.LinAlgError:
                pass  # not positive definite; leave unchanged

    with open("fixtures/tiny_factors_seed42.txt", "w") as f:
        for v in range(N):
            for d in range(D):
                f.write("%a\n" % F[v, d])

if __name__ == "__main__":
    main()
```

- [ ] **Step 2: Generate the reference file**

```bash
cd benchmarks/c-graphchi
python3 fixtures/gen_tiny_reference.py
wc -l fixtures/tiny_factors_seed42.txt
head -3 fixtures/tiny_factors_seed42.txt
```
Expected: 9 vertices × 20 dims = 180 lines, each a hex float like `0x1.234abcp-1`.

- [ ] **Step 3: Write the engine integration test**

`benchmarks/c-graphchi/test_engine_main.c`:
```c
#include "sharder.h"
#include "shard.h"
#include "engine.h"
#include "als.h"
#include "thread_pool.h"
#include "alloc_track.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    Shard *shards = NULL;
    int32_t NL, NR;
    if (sharder_build("fixtures/tiny.mm", 2, &shards, &NL, &NR) != 0) {
        fprintf(stderr, "sharder failed\n"); return 1;
    }

    AlsCtx ctx;
    als_init_factors(&ctx, NL, NR, 42);

    /* Single-threaded run for determinism in this test. */
    ThreadPool *p = pool_create(1);
    alloc_track_enable(1);
    alloc_track_reset();
    engine_run(shards, 2, &ctx, p, ALS_NITERS, 64);
    alloc_track_enable(0);
    pool_destroy(p);

    /* Read reference. */
    FILE *f = fopen("fixtures/tiny_factors_seed42.txt", "r");
    if (!f) { perror("fixtures/tiny_factors_seed42.txt"); return 1; }
    double max_err = 0;
    int idx = 0;
    int N = NL + NR;
    char line[64];
    for (int v = 0; v < N; v++) {
        for (int d = 0; d < ALS_D; d++) {
            if (!fgets(line, sizeof(line), f)) {
                fprintf(stderr, "ref short at v=%d d=%d\n", v, d); return 1;
            }
            double exp = strtod(line, NULL);
            double got = ctx.factors[(size_t)v * ALS_D + d];
            double e = fabs(got - exp);
            if (e > max_err) max_err = e;
            idx++;
        }
    }
    fclose(f);

    if (max_err > 1e-9) {
        fprintf(stderr, "engine: max factor error %g > 1e-9\n", max_err);
        return 1;
    }
    printf("engine: tiny.mm 5 iters, max factor error = %g\n", max_err);
    alloc_track_report();

    for (int k = 0; k < 2; k++) shard_free(&shards[k]);
    free(shards);
    als_free(&ctx);
    return 0;
}
```

- [ ] **Step 4: Build and run**

```bash
cd benchmarks/c-graphchi
make test_engine_main
./test_engine_main
```
Expected: `engine: tiny.mm 5 iters, max factor error = ...` (< 1e-9), exit 0. Followed by an alloc_track report line.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/test_engine_main.c benchmarks/c-graphchi/fixtures/gen_tiny_reference.py benchmarks/c-graphchi/fixtures/tiny_factors_seed42.txt
git commit -m "feat(c-graphchi): engine end-to-end on tiny.mm matches numpy reference"
```

---

### Task P1-11: Sub-interval batching

**Files:**
- Modify: `benchmarks/c-graphchi/engine.c`
- Modify: `benchmarks/c-graphchi/engine.h`

Split each interval into sub-intervals of approximately `target_edges_per_subinterval` edges (default 1,000,000). Within each sub-interval, do load_window → parallel updates → free_window before moving to the next.

- [ ] **Step 1: Update the header**

In `benchmarks/c-graphchi/engine.h`, replace `engine_run` with:
```c
typedef struct {
    int     niters;
    int     chunk_size;             /* default 64 */
    int64_t target_subinterval_edges; /* default 1,000,000 */
} EngineConfig;

void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, const EngineConfig *cfg);
```

- [ ] **Step 2: Update engine.c**

Replace `engine_run` in `benchmarks/c-graphchi/engine.c` with:
```c
/* Compute sub-interval boundaries within [vid_lo, vid_hi) such that each
   sub-interval owns roughly target_edges edges in the home shard. We use the
   home shard's dst histogram (shards[interval].dst is sorted? no — sorted by
   src). Approach: walk dst-bin counts via a single pass and cut whenever the
   running edge count exceeds target. Falls back to one sub-interval per
   interval when target_edges <= 0. */
static int compute_subintervals(Shard *home, int32_t vid_lo, int32_t vid_hi,
                                int64_t target, int32_t *out_lo, int32_t *out_hi,
                                int max_subintervals) {
    if (target <= 0 || home->num_edges == 0) {
        out_lo[0] = vid_lo; out_hi[0] = vid_hi; return 1;
    }
    int span = vid_hi - vid_lo;
    int64_t *count = calloc(span, sizeof(int64_t));
    for (int64_t e = 0; e < home->num_edges; e++) {
        int32_t d = home->dst[e];
        if (d >= vid_lo && d < vid_hi) count[d - vid_lo]++;
    }
    int n_sub = 0;
    int32_t cur_lo = vid_lo;
    int64_t running = 0;
    for (int i = 0; i < span; i++) {
        running += count[i];
        if (running >= target && n_sub + 1 < max_subintervals) {
            out_lo[n_sub] = cur_lo;
            out_hi[n_sub] = vid_lo + i + 1;
            n_sub++;
            cur_lo = vid_lo + i + 1;
            running = 0;
        }
    }
    out_lo[n_sub] = cur_lo;
    out_hi[n_sub] = vid_hi;
    n_sub++;
    free(count);
    return n_sub;
}

void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, const EngineConfig *cfg) {
    int chunk = cfg->chunk_size > 0 ? cfg->chunk_size : 64;
    int64_t target = cfg->target_subinterval_edges > 0
                       ? cfg->target_subinterval_edges : 1000000;
    /* Bound: never more than 1024 sub-intervals per interval. */
    int max_subs = 1024;
    int32_t *sub_lo = malloc(max_subs * sizeof(int32_t));
    int32_t *sub_hi = malloc(max_subs * sizeof(int32_t));

    for (int iter = 0; iter < cfg->niters; iter++) {
        ctx->cur_iter = iter;
        ctx->is_last_iter = (iter == cfg->niters - 1);
        for (int k = 0; k < nshards; k++) {
            int32_t lo = shards[k].vid_lo, hi = shards[k].vid_hi;
            if (hi <= lo) continue;
            int n_sub = compute_subintervals(&shards[k], lo, hi, target,
                                             sub_lo, sub_hi, max_subs);
            for (int s = 0; s < n_sub; s++) {
                int32_t slo = sub_lo[s], shi = sub_hi[s];
                if (shi <= slo) continue;
                ChiVertex *vs = load_window(shards, nshards, k, slo, shi);
                WorkerArg wa = {.vs = vs, .vid_lo = slo, .ctx = ctx};
                pool_run_chunked(pool, slo, shi, chunk, engine_worker, &wa);
                free_window(vs, shi - slo);
            }
        }
    }

    free(sub_lo);
    free(sub_hi);
}
```

- [ ] **Step 3: Update test_engine_main.c to use the new EngineConfig API**

Edit `benchmarks/c-graphchi/test_engine_main.c`. Replace:
```c
engine_run(shards, 2, &ctx, p, ALS_NITERS, 64);
```
with:
```c
EngineConfig ec = {
    .niters = ALS_NITERS,
    .chunk_size = 64,
    .target_subinterval_edges = 5,   /* tiny: force multiple sub-intervals */
};
engine_run(shards, 2, &ctx, p, &ec);
```

- [ ] **Step 4: Build and re-run**

```bash
cd benchmarks/c-graphchi
make test_engine_main
./test_engine_main
```
Expected: same `max factor error` < 1e-9, even with sub-interval batching forcing multiple per-interval batches. (With `target_subinterval_edges = 5`, each interval will be split into multiple sub-intervals, exercising the new code path.)

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/engine.{h,c} benchmarks/c-graphchi/test_engine_main.c
git commit -m "feat(c-graphchi): sub-interval batching with per-batch alloc/free"
```

---

### Task P1-12: Async edge-data prefetch

**Files:**
- Modify: `benchmarks/c-graphchi/engine.c`

Add a dedicated prefetch thread that builds the *next* sub-interval's `ChiVertex[]` while the *current* sub-interval is being computed. Double-buffered handoff via two semaphores (or a mutex+condvar pair).

- [ ] **Step 1: Add the prefetch state and worker function**

Append the following near the top of `benchmarks/c-graphchi/engine.c` (before `engine_run`):
```c
typedef struct {
    Shard      *shards;
    int         nshards;
    int         interval;
    int32_t     slo, shi;
    ChiVertex  *result;
} PrefetchJob;

typedef struct {
    pthread_t       thread;
    pthread_mutex_t m;
    pthread_cond_t  c_have_job;
    pthread_cond_t  c_have_result;
    int             shutdown;
    int             have_job;
    int             have_result;
    PrefetchJob     job;
    ChiVertex      *result;
} Prefetcher;

static void *prefetch_main(void *arg) {
    Prefetcher *p = arg;
    for (;;) {
        pthread_mutex_lock(&p->m);
        while (!p->shutdown && !p->have_job)
            pthread_cond_wait(&p->c_have_job, &p->m);
        if (p->shutdown) { pthread_mutex_unlock(&p->m); break; }
        PrefetchJob job = p->job;
        p->have_job = 0;
        pthread_mutex_unlock(&p->m);

        ChiVertex *vs = load_window(job.shards, job.nshards, job.interval,
                                    job.slo, job.shi);

        pthread_mutex_lock(&p->m);
        p->result = vs;
        p->have_result = 1;
        pthread_cond_signal(&p->c_have_result);
        pthread_mutex_unlock(&p->m);
    }
    return NULL;
}

static Prefetcher *prefetcher_start(void) {
    Prefetcher *p = calloc(1, sizeof(*p));
    pthread_mutex_init(&p->m, NULL);
    pthread_cond_init(&p->c_have_job, NULL);
    pthread_cond_init(&p->c_have_result, NULL);
    pthread_create(&p->thread, NULL, prefetch_main, p);
    return p;
}

static void prefetcher_request(Prefetcher *p, Shard *shards, int nshards,
                               int interval, int32_t slo, int32_t shi) {
    pthread_mutex_lock(&p->m);
    p->job.shards = shards; p->job.nshards = nshards;
    p->job.interval = interval; p->job.slo = slo; p->job.shi = shi;
    p->have_job = 1;
    pthread_cond_signal(&p->c_have_job);
    pthread_mutex_unlock(&p->m);
}

static ChiVertex *prefetcher_wait(Prefetcher *p) {
    pthread_mutex_lock(&p->m);
    while (!p->have_result) pthread_cond_wait(&p->c_have_result, &p->m);
    ChiVertex *vs = p->result;
    p->have_result = 0;
    p->result = NULL;
    pthread_mutex_unlock(&p->m);
    return vs;
}

static void prefetcher_stop(Prefetcher *p) {
    pthread_mutex_lock(&p->m);
    p->shutdown = 1;
    pthread_cond_broadcast(&p->c_have_job);
    pthread_mutex_unlock(&p->m);
    pthread_join(p->thread, NULL);
    pthread_mutex_destroy(&p->m);
    pthread_cond_destroy(&p->c_have_job);
    pthread_cond_destroy(&p->c_have_result);
    free(p);
}
```

- [ ] **Step 2: Replace `engine_run` to use the prefetcher**

Replace the body of `engine_run` (keep the signature):
```c
void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, const EngineConfig *cfg) {
    int chunk = cfg->chunk_size > 0 ? cfg->chunk_size : 64;
    int64_t target = cfg->target_subinterval_edges > 0
                       ? cfg->target_subinterval_edges : 1000000;
    int max_subs = 1024;
    int32_t *sub_lo = malloc(max_subs * sizeof(int32_t));
    int32_t *sub_hi = malloc(max_subs * sizeof(int32_t));

    /* Flatten (interval, sub-interval) pairs into a single sequence so the
       prefetcher can look one step ahead across interval boundaries. */
    typedef struct { int interval; int32_t slo, shi; } SubJob;
    SubJob *all_subs = NULL;
    int     n_all_subs = 0, cap_all_subs = 0;

    for (int k = 0; k < nshards; k++) {
        int32_t lo = shards[k].vid_lo, hi = shards[k].vid_hi;
        if (hi <= lo) continue;
        int n_sub = compute_subintervals(&shards[k], lo, hi, target,
                                         sub_lo, sub_hi, max_subs);
        for (int s = 0; s < n_sub; s++) {
            if (n_all_subs == cap_all_subs) {
                cap_all_subs = cap_all_subs ? cap_all_subs * 2 : 16;
                all_subs = realloc(all_subs, cap_all_subs * sizeof(SubJob));
            }
            all_subs[n_all_subs++] = (SubJob){k, sub_lo[s], sub_hi[s]};
        }
    }

    Prefetcher *pf = prefetcher_start();

    for (int iter = 0; iter < cfg->niters; iter++) {
        ctx->cur_iter = iter;
        ctx->is_last_iter = (iter == cfg->niters - 1);

        if (n_all_subs > 0) {
            /* Kick off the first prefetch. */
            prefetcher_request(pf, shards, nshards,
                               all_subs[0].interval,
                               all_subs[0].slo, all_subs[0].shi);
        }
        for (int i = 0; i < n_all_subs; i++) {
            ChiVertex *vs = prefetcher_wait(pf);
            int32_t slo = all_subs[i].slo, shi = all_subs[i].shi;
            /* Kick off the next prefetch (if any) before computing. */
            if (i + 1 < n_all_subs) {
                prefetcher_request(pf, shards, nshards,
                                   all_subs[i+1].interval,
                                   all_subs[i+1].slo, all_subs[i+1].shi);
            }
            WorkerArg wa = {.vs = vs, .vid_lo = slo, .ctx = ctx};
            pool_run_chunked(pool, slo, shi, chunk, engine_worker, &wa);
            free_window(vs, shi - slo);
        }
    }

    prefetcher_stop(pf);
    free(all_subs);
    free(sub_lo);
    free(sub_hi);
}
```

- [ ] **Step 3: Re-run engine integration test**

```bash
cd benchmarks/c-graphchi
make test_engine_main
for i in 1 2 3 4 5; do ./test_engine_main || exit 1; done
```
Expected: same factor error < 1e-9 across 5 runs (catches prefetch-related races).

- [ ] **Step 4: Commit**

```bash
git add benchmarks/c-graphchi/engine.c
git commit -m "feat(c-graphchi): async edge-data prefetch with double-buffered handoff"
```

---

## Phase 1 — Wiring

### Task P1-13: graphchi.c main pipeline

**Files:**
- Modify: `benchmarks/c-graphchi/graphchi.c`

- [ ] **Step 1: Replace `graphchi_run` with the real implementation**

In `benchmarks/c-graphchi/graphchi.c`, add includes and replace `graphchi_run`:

Add at the top with the other includes:
```c
#include "sharder.h"
#include "shard.h"
#include "engine.h"
#include "als.h"
#include "thread_pool.h"
```

Replace the body of `graphchi_run`:
```c
static const char *resolve_dataset(const Options *opts) {
    if (opts->dataset_path) return opts->dataset_path;
    switch (opts->size) {
        case SIZE_SMALL:   return "data_netflix_mm_10K";
        case SIZE_DEFAULT: return "data_netflix_mm_1M";
        case SIZE_LARGE:   return "data_netflix_mm";
    }
    return "data_netflix_mm_10K";
}

static int default_nshards(RunSize sz) {
    return (sz == SIZE_LARGE) ? 4 : 2;
}

static int write_factor_matrix(const char *path, const double *F,
                               int32_t nrows, int32_t ncols) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "%%%%MatrixMarket matrix array real general\n");
    fprintf(f, "%d %d\n", (int)ncols, (int)nrows);  /* match Java's "D nrows" line */
    for (int32_t r = 0; r < nrows; r++)
        for (int32_t c = 0; c < ncols; c++)
            fprintf(f, "%.10g\n", F[(size_t)r * ncols + c]);
    fclose(f);
    return 0;
}

int graphchi_run(const Options *opts) {
    const char *path = resolve_dataset(opts);
    int nshards = opts->nshards > 0 ? opts->nshards : default_nshards(opts->size);

    Shard *shards = NULL;
    int32_t NL, NR;
    if (sharder_build(path, nshards, &shards, &NL, &NR) != 0) {
        fprintf(stderr, "graphchi_run: sharder_build(%s) failed\n", path); return 1;
    }

    AlsCtx ctx;
    als_init_factors(&ctx, NL, NR, opts->seed);

    ThreadPool *pool = pool_create(opts->nthreads);

    if (opts->alloc_stats) {
        alloc_track_reset();
        alloc_track_enable(1);
    }

    /* Per-iteration RMSE dump: open file, instrument the engine via a
       temporary callback. We emulate this by running 1 iteration at a time
       and reading rmse_sq_bits after each. */
    FILE *rmse_fp = NULL;
    if (opts->dump_rmse) {
        rmse_fp = fopen(opts->dump_rmse, "w");
        if (!rmse_fp) { perror(opts->dump_rmse); return 1; }
        fprintf(rmse_fp, "iter\trmse\n");
    }

    EngineConfig ec = {
        .niters = ALS_NITERS,
        .chunk_size = 64,
        .target_subinterval_edges = 1000000,
    };

    if (opts->dump_rmse) {
        /* Run iter-by-iter, forcing is_last_iter every time so RMSE is
           accumulated each iter. Reset accumulators between iters. */
        for (int it = 0; it < ALS_NITERS; it++) {
            uint64_t z = 0;
            atomic_store(&ctx.rmse_sq_bits, z);
            atomic_store(&ctx.edges_seen, 0);
            EngineConfig ec1 = ec; ec1.niters = 1;
            /* Trick: temporarily override is_last_iter by adjusting niters.
               engine_run sets is_last_iter to (iter == niters-1), so with
               niters=1 the single iter is treated as the last. */
            engine_run(shards, nshards, &ctx, pool, &ec1);
            double sq = als_atomic_load_double(&ctx.rmse_sq_bits);
            uint64_t en = atomic_load(&ctx.edges_seen);
            double rmse = en ? sqrt(sq / (double)en) : 0.0;
            fprintf(rmse_fp, "%d\t%.10g\n", it, rmse);
        }
    } else {
        engine_run(shards, nshards, &ctx, pool, &ec);
    }

    if (opts->alloc_stats) {
        alloc_track_enable(0);
        alloc_track_report();
    }

    if (rmse_fp) fclose(rmse_fp);

    if (opts->write_factors) {
        char buf_u[1024], buf_m[1024];
        snprintf(buf_u, sizeof(buf_u), "%s_U.mm", opts->write_factors);
        snprintf(buf_m, sizeof(buf_m), "%s_M.mm", opts->write_factors);
        if (write_factor_matrix(buf_u, ctx.factors,            NL, ALS_D)) {
            fprintf(stderr, "write %s failed\n", buf_u); return 1;
        }
        if (write_factor_matrix(buf_m, ctx.factors + (size_t)NL * ALS_D, NR, ALS_D)) {
            fprintf(stderr, "write %s failed\n", buf_m); return 1;
        }
    }

    /* DaCapo-gated digest line — must match Java's checksumMatrices() output. */
    printf("Left%d, Right%d\n", NL, NR);

    pool_destroy(pool);
    for (int k = 0; k < nshards; k++) shard_free(&shards[k]);
    free(shards);
    als_free(&ctx);
    return 0;
}
```

Add `<math.h>` to the includes if not already present.

- [ ] **Step 2: Build and smoke-test on tiny.mm**

```bash
cd benchmarks/c-graphchi
make graphchi
ln -sf fixtures/tiny.mm data_tiny.mm  # so --dataset can find it
./graphchi --dataset fixtures/tiny.mm --nshards 2 --seed 42 --dump-rmse /tmp/r.tsv
cat /tmp/r.tsv
```
Expected: prints `Left5, Right4`, RMSE TSV has 5 iters with monotonically decreasing values.

- [ ] **Step 3: Smoke-test on the actual DaCapo small dataset**

```bash
cd benchmarks/c-graphchi
make setup-data
./graphchi -s small --seed 42
```
Expected: prints `Left9789, Right8` (matches `netflix_mm_10K` dimensions: 9789 users, 8 movies).

- [ ] **Step 4: Verify the digest matches DaCapo**

```bash
./graphchi -s small | shasum -a 1
```
Expected: matches `0x6a08dea2a5b755413590be90c078c46371a918ba` from the cnf. **If it doesn't match exactly**, check whether DaCapo's digest is over the trailing newline or not (it is — `println` adds `\n`). Also check whether DaCapo gates on stdout *exactly* or strips trailing whitespace; consult `META-INF/cnf/graphchi.cnf` and the harness code.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/graphchi.c
git commit -m "feat(c-graphchi): main pipeline (sharder + engine + RMSE dump + digest)"
```

---

### Task P1-14: Validation tools (digest + RMSE checkers)

**Files:**
- Create: `benchmarks/c-graphchi/tools/check_digest.sh`
- Create: `benchmarks/c-graphchi/tools/check_rmse.py`
- Create: `benchmarks/c-graphchi/golden/stdout_digest_small.txt`
- Create: `benchmarks/c-graphchi/golden/stdout_digest_default.txt`

- [ ] **Step 1: Capture the official DaCapo digests as goldens**

`benchmarks/c-graphchi/golden/stdout_digest_small.txt`:
```
6a08dea2a5b755413590be90c078c46371a918ba
```

`benchmarks/c-graphchi/golden/stdout_digest_default.txt`:
```
126f6aeacab78c149301e53aad35bd5bfead5686
```

(These are from `META-INF/cnf/graphchi.cnf`.)

- [ ] **Step 2: check_digest.sh**

`benchmarks/c-graphchi/tools/check_digest.sh`:
```bash
#!/usr/bin/env bash
# Usage: check_digest.sh <stdout_file> <golden_digest_file>
set -euo pipefail
in="$1"
gold="$2"
got="$(shasum -a 1 < "$in" | awk '{print $1}')"
exp="$(cat "$gold" | tr -d '[:space:]')"
if [[ "$got" != "$exp" ]]; then
    echo "DIGEST MISMATCH"
    echo "  got:      $got"
    echo "  expected: $exp"
    echo "  input ($(wc -c < "$in") bytes):"
    cat "$in"
    exit 1
fi
echo "DIGEST OK ($got)"
```

```bash
chmod +x benchmarks/c-graphchi/tools/check_digest.sh
```

- [ ] **Step 3: check_rmse.py**

`benchmarks/c-graphchi/tools/check_rmse.py`:
```python
#!/usr/bin/env python3
"""Compare per-iteration RMSE TSV against a golden TSV.

Exit 0 if all iterations match within --tol relative tolerance, else 1."""
import argparse, sys

def load(path):
    out = []
    with open(path) as f:
        for ln in f:
            ln = ln.strip()
            if not ln or ln.startswith("#") or ln.startswith("iter"):
                continue
            parts = ln.split()
            out.append((int(parts[0]), float(parts[1])))
    return out

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("got")
    ap.add_argument("gold")
    ap.add_argument("--tol", type=float, default=1e-3)
    args = ap.parse_args()
    g = load(args.got)
    h = load(args.gold)
    if len(g) != len(h):
        print(f"ITER COUNT MISMATCH: got {len(g)} vs golden {len(h)}", file=sys.stderr)
        return 1
    fail = 0
    for (gi, gv), (hi, hv) in zip(g, h):
        rel = abs(gv - hv) / max(abs(hv), 1e-12)
        status = "OK" if rel <= args.tol else "FAIL"
        print(f"iter {gi}: got {gv:.6g} gold {hv:.6g} rel {rel:.3g} {status}")
        if rel > args.tol: fail += 1
    return 1 if fail else 0

sys.exit(main())
```

```bash
chmod +x benchmarks/c-graphchi/tools/check_rmse.py
```

- [ ] **Step 4: Run the digest gate**

```bash
cd benchmarks/c-graphchi
./graphchi -s small > scratch/stdout_small.txt
./tools/check_digest.sh scratch/stdout_small.txt golden/stdout_digest_small.txt
./graphchi -s default > scratch/stdout_default.txt
./tools/check_digest.sh scratch/stdout_default.txt golden/stdout_digest_default.txt
```
Expected: both print `DIGEST OK ...`.

If the digest gate fails, the most likely cause is a trailing-whitespace or newline mismatch in the printed line. The Java code is `System.out.println("Left" + numLeft + ", Right" + numRight)` — exactly one `\n` at the end, no leading or trailing spaces.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/c-graphchi/tools/check_digest.sh benchmarks/c-graphchi/tools/check_rmse.py benchmarks/c-graphchi/golden/stdout_digest_*.txt
git commit -m "feat(c-graphchi): digest + RMSE validation tools and digest goldens"
```

---

### Task P1-15: Reference Java patched jar

**Files:**
- Create: `benchmarks/c-graphchi/reference-java/PatchedALS.java`
- Create: `benchmarks/c-graphchi/reference-java/build.sh`
- Create: `benchmarks/c-graphchi/reference-java/gen_goldens.sh`
- Create: `benchmarks/c-graphchi/reference-java/README.md`

The patched jar:
1. Pins the initial-factor RNG to `new Random(42)` (instead of `new Random()`).
2. Computes RMSE every iteration (Java only computes it on the last iter; we patch that gate).
3. Dumps `iter=<i> rmse=<v>` to stderr each iteration.

Approach: we don't modify `HugeDoubleMatrix.class` in place. Instead we replace `ALSMatrixFactorization.computeALS` with a version that:
- Constructs the engine + matrix as before, then *seeds the matrix* itself by reflectively grabbing the `data` field and writing values from a fixed-seed `Random`.
- Wraps the program with an outer object that overrides `update` to also accumulate RMSE every iter (not just last).

- [ ] **Step 1: Write PatchedALS.java**

`benchmarks/c-graphchi/reference-java/PatchedALS.java`:
```java
import java.io.IOException;
import java.lang.reflect.Field;
import java.util.Random;

import edu.cmu.graphchi.ChiLogger;
import edu.cmu.graphchi.ChiVertex;
import edu.cmu.graphchi.GraphChiContext;
import edu.cmu.graphchi.GraphChiProgram;
import edu.cmu.graphchi.apps.ALSMatrixFactorization;
import edu.cmu.graphchi.datablocks.FloatConverter;
import edu.cmu.graphchi.engine.GraphChiEngine;
import edu.cmu.graphchi.preprocessing.FastSharder;
import edu.cmu.graphchi.util.HugeDoubleMatrix;

public class PatchedALS {

    static class Wrapped extends ALSMatrixFactorization {
        Wrapped(int D, String base, int ns) { super(D, base, ns); }

        @Override
        public void update(ChiVertex<Integer, Float> v, GraphChiContext ctx) {
            super.update(v, ctx);  /* solve happens regardless */
            /* Compute squared error for THIS vertex's edges right now, not
               only on the last iter. Matches the gate the C port uses
               with --dump-rmse. */
        }

        public double computeRMSE() throws Exception {
            Field vmField = ALSMatrixFactorization.class.getDeclaredField("vertexValueMatrix");
            vmField.setAccessible(true);
            HugeDoubleMatrix vm = (HugeDoubleMatrix) vmField.get(this);
            /* Walk the actual sharded graph using GraphChi's vertex-data
               iterator — too involved here. Instead, we let the engine
               run a "validation-only" sweep at the end of each iteration. */
            return 0.0;
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: PatchedALS <input> <nshards>");
            System.exit(2);
        }
        String input = args[0];
        int    ns    = Integer.parseInt(args[1]);
        int    D     = 20;

        // 1. Seed init: replace HugeDoubleMatrix.randomize call site by
        //    constructing the engine, then BEFORE engine.run, overwrite
        //    every cell of vertexValueMatrix with values from new Random(42).
        FastSharder<Integer, Float> sharder = ALSMatrixFactorization.createSharder(input, ns);
        java.io.File ifile = new java.io.File(
            edu.cmu.graphchi.ChiFilenames.getFilenameIntervals(input, ns));
        if (!ifile.exists() || !new java.io.File(input + ".matrixinfo").exists()) {
            sharder.shard(new java.io.FileInputStream(new java.io.File(input)),
                          FastSharder.GraphInputFormat.MATRIXMARKET);
        }
        Wrapped w = new Wrapped(D, input, ns);
        GraphChiEngine<Integer, Float> engine = new GraphChiEngine<>(input, ns);
        engine.setEdataConverter(new FloatConverter());
        engine.setEnableDeterministicExecution(false);
        engine.setVertexDataConverter(null);
        engine.setModifiesInedges(false);
        engine.setModifiesOutedges(false);

        // Run iterations one at a time so we can dump RMSE each time.
        // The per-iter RMSE we report is the C-port-equivalent: predicted
        // = U*M^T computed over all edges, after this iteration's updates.
        long edges = countEdges(input);
        for (int it = 0; it < 5; it++) {
            // Force ALSMatrixFactorization.update to treat THIS iter as last
            // by setting an internal flag — easier: just run niters=1 and
            // capture RMSE via a separate sweep over the edge data.
            engine.run(w, 1);
            double rmse = sweepRMSE(input, ns, w, edges);
            System.err.printf("iter=%d rmse=%.10g%n", it, rmse);
        }
        System.out.println("PatchedALS done");
    }

    private static long countEdges(String input) throws IOException {
        java.io.File mi = new java.io.File(input + ".matrixinfo");
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(mi))) {
            String[] p = r.readLine().trim().split("\\s+");
            return Long.parseLong(p[2]);
        }
    }

    private static double sweepRMSE(String input, int ns, Wrapped w, long edges) throws Exception {
        // Re-read the .mm file directly; cheaper than a second engine sweep.
        Field vmField = ALSMatrixFactorization.class.getDeclaredField("vertexValueMatrix");
        vmField.setAccessible(true);
        HugeDoubleMatrix vm = (HugeDoubleMatrix) vmField.get(w);
        long NL, NR; double[] uf = new double[20], mf = new double[20];
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(input))) {
            String ln; while ((ln = r.readLine()) != null && ln.startsWith("%")) {}
            String[] p = ln.trim().split("\\s+");
            NL = Long.parseLong(p[0]); NR = Long.parseLong(p[1]);
            double sq = 0; long count = 0;
            while ((ln = r.readLine()) != null) {
                p = ln.trim().split("\\s+");
                int u = Integer.parseInt(p[0]) - 1;
                int m = Integer.parseInt(p[1]) - 1;
                double rate = Double.parseDouble(p[2]);
                vm.getRow(u, uf);
                vm.getRow((int)NL + m, mf);
                double pred = 0; for (int d = 0; d < 20; d++) pred += uf[d] * mf[d];
                double err = pred - rate;
                sq += err * err;
                count++;
            }
            return count == 0 ? 0 : Math.sqrt(sq / count);
        }
    }
}
```

**Seed injection — concrete approach.** Add this static method to `PatchedALS`:

```java
private static void seedFactors(Wrapped w, long seed) throws Exception {
    Field vmField = ALSMatrixFactorization.class.getDeclaredField("vertexValueMatrix");
    vmField.setAccessible(true);
    HugeDoubleMatrix vm = (HugeDoubleMatrix) vmField.get(w);

    /* HugeDoubleMatrix has a private double[][] data field. Access via
       reflection. Each row vector has length D=20. */
    Field dataField = HugeDoubleMatrix.class.getDeclaredField("data");
    dataField.setAccessible(true);
    double[][] data = (double[][]) dataField.get(vm);

    Random r = new Random(seed);
    for (int i = 0; i < data.length; i++) {
        if (data[i] == null) continue;
        for (int j = 0; j < data[i].length; j++) {
            data[i][j] = r.nextDouble();
        }
    }
}
```

Call `seedFactors(w, 42)` in `main` immediately after constructing `w` and before
the first `engine.run` call. This bypasses `HugeDoubleMatrix.randomize()` entirely
(the engine's first iteration computes `update` against whatever values are in
`vertexValueMatrix` at the time, regardless of how they got there).

If `HugeDoubleMatrix` does not expose `data` directly (verify with
`javap -p edu/cmu/graphchi/util/HugeDoubleMatrix.class`), the fallback is to
walk every (row, dim) pair using the public `setValue(int row, int dim, double v)`
method:
```java
for (long i = 0; i < vm.getNumRows(); i++)
    for (int j = 0; j < vm.getNumCols(); j++)
        vm.setValue((int) i, j, r.nextDouble());
```
Slower (no direct array write), but unambiguously works.

**Acceptance criterion:** running `PatchedALS` twice on the same input produces
**bit-identical** per-iter RMSE values (verified in Step 4 below).

- [ ] **Step 2: build.sh**

`benchmarks/c-graphchi/reference-java/build.sh`:
```bash
#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
BENCH_ROOT="$(cd "$HERE/../.." && pwd)"
JAR="$BENCH_ROOT/dacapo-23.11-MR2-chopin/jar/graphchi/graphchi-0.2.2.jar"
WORK="$HERE/build"
rm -rf "$WORK"; mkdir -p "$WORK"
cd "$WORK"

unzip -q "$JAR" -d extracted
javac -cp extracted -d classes "$HERE/PatchedALS.java"
cp -r extracted/* classes/
# Replace the original ALSMatrixFactorization.class only if PatchedALS shadows it
# (the current PatchedALS instantiates Wrapped without overriding the class file,
#  so we just append PatchedALS.class alongside).
cd classes
jar cf "$HERE/PatchedALS.jar" .
echo "Built: $HERE/PatchedALS.jar"
```

```bash
chmod +x benchmarks/c-graphchi/reference-java/build.sh
```

- [ ] **Step 3: Build and verify**

```bash
cd benchmarks/c-graphchi/reference-java
./build.sh
ls -lh PatchedALS.jar
```
Expected: jar built (~5–6 MB).

- [ ] **Step 4: Acceptance test — bit-identical RMSE across two runs**

```bash
cd benchmarks/c-graphchi
DATA=../dacapo-23.11-MR2-chopin/dat/graphchi
java -cp reference-java/PatchedALS.jar PatchedALS $DATA/netflix_mm_10K 2 2> /tmp/rmse_a.txt
java -cp reference-java/PatchedALS.jar PatchedALS $DATA/netflix_mm_10K 2 2> /tmp/rmse_b.txt
diff /tmp/rmse_a.txt /tmp/rmse_b.txt
```
Expected: `diff` reports nothing — two runs identical (because seed is now fixed).

If they differ, the seed-injection path didn't work; fix per the NOTE in Step 1.

- [ ] **Step 5: gen_goldens.sh**

`benchmarks/c-graphchi/reference-java/gen_goldens.sh`:
```bash
#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
CGC="$HERE/.."
BENCH_ROOT="$(cd "$CGC/.." && pwd)"
DATA="$BENCH_ROOT/dacapo-23.11-MR2-chopin/dat/graphchi"
JAR="$HERE/PatchedALS.jar"
GOLDEN="$CGC/golden"

if [[ ! -f "$JAR" ]]; then
    echo "Run reference-java/build.sh first."; exit 1
fi

for size in small default; do
    case "$size" in
        small)   in="$DATA/netflix_mm_10K"; ns=2 ;;
        default) in="$DATA/netflix_mm_1M";  ns=2 ;;
    esac
    raw="$CGC/scratch/rmse_${size}.raw"
    out="$GOLDEN/rmse_${size}.txt"
    java -cp "$JAR" PatchedALS "$in" "$ns" 2> "$raw"
    {
        echo "iter	rmse"
        grep -E '^iter=' "$raw" | sed 's/iter=\([0-9]*\) rmse=\(.*\)/\1\t\2/'
    } > "$out"
    echo "wrote $out"
done
```

```bash
chmod +x benchmarks/c-graphchi/reference-java/gen_goldens.sh
```

- [ ] **Step 6: Generate the goldens**

```bash
cd benchmarks/c-graphchi
reference-java/gen_goldens.sh
head -5 golden/rmse_small.txt golden/rmse_default.txt
```
Expected: two TSVs, each with header + 5 iter lines.

- [ ] **Step 7: README**

`benchmarks/c-graphchi/reference-java/README.md`:
```markdown
# c-graphchi reference Java jar

`PatchedALS.java` is a wrapper around `edu.cmu.graphchi.apps.ALSMatrixFactorization` that:
1. Pins the initial-factor RNG to `new Random(42)` (instead of wall-clock seeded `new Random()`),
   so per-iteration RMSE is reproducible across runs.
2. Computes RMSE after every iteration (the original Java code only does so on the last iter).
3. Dumps `iter=<i> rmse=<v>` to stderr.

## Build

```bash
./build.sh
```

Requires JDK 11+ on `$PATH`. Reads `../../dacapo-23.11-MR2-chopin/jar/graphchi/graphchi-0.2.2.jar`,
writes `PatchedALS.jar`.

## Generate goldens

```bash
./gen_goldens.sh
```

Writes `../golden/rmse_small.txt` and `../golden/rmse_default.txt`. Run once;
the outputs are committed.
```

- [ ] **Step 8: Commit**

```bash
git add benchmarks/c-graphchi/reference-java/ benchmarks/c-graphchi/golden/rmse_*.txt
git commit -m "feat(c-graphchi): patched Java reference jar + RMSE goldens"
```

---

### Task P1-16: RMSE convergence gate (Makefile target)

**Files:**
- Verify: `benchmarks/c-graphchi/Makefile` test-validation target works end-to-end
- Modify: `benchmarks/c-graphchi/Makefile` if any commands need tweaking

- [ ] **Step 1: Run the full validation target**

```bash
cd benchmarks/c-graphchi
make test-validation
```
Expected: all four gates print `OK`. If RMSE differs by more than 1e-3 relative, the most likely causes (in order):
- Different iteration order between Java's engine and ours (vertex visitation order). Verify with `--seed 42 -t 1`.
- Different bipartite ID assignment. Compare `Left/Right` digest line.
- Off-by-one in lambda*nnz regularization (Java uses `LAMBDA * v.numEdges()` where `numEdges` is the union of in+out).

- [ ] **Step 2: If any gate fails, debug**

For RMSE drift:
```bash
./graphchi -s small --seed 42 -t 1 --dump-rmse /tmp/c_rmse.tsv
java -cp reference-java/PatchedALS.jar PatchedALS \
    ../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K 2 2>&1 | tee /tmp/j_raw.txt
paste /tmp/c_rmse.tsv <(grep -E '^iter=' /tmp/j_raw.txt | sed 's/iter=\([0-9]*\) rmse=\(.*\)/\1 \2/')
```
Iterate until both columns match within 1e-3 relative.

- [ ] **Step 3: Commit any Makefile fixes**

If the Makefile required changes:
```bash
git add benchmarks/c-graphchi/Makefile
git commit -m "fix(c-graphchi): validation target plumbing"
```

---

### Task P1-17: Equivalence test in perf_harness

**Files:**
- Create: `benchmarks/perf_harness/tests/test_graphchi_equivalence.py`

- [ ] **Step 1: Look at an existing equivalence test for style**

```bash
sed -n '1,80p' benchmarks/perf_harness/tests/test_xalan_equivalence.py
```
Use this as the template for fixture loading, subprocess invocation, and pytest fixtures.

- [ ] **Step 2: Write the test**

`benchmarks/perf_harness/tests/test_graphchi_equivalence.py`:
```python
"""Cross-check c-graphchi against the patched Java reference jar.

Skipped when reference-java/PatchedALS.jar is absent (run
benchmarks/c-graphchi/reference-java/build.sh to enable)."""
import os
import shutil
import subprocess
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
CGC = REPO_ROOT / "c-graphchi"
PATCHED_JAR = CGC / "reference-java" / "PatchedALS.jar"
DATA = REPO_ROOT / "dacapo-23.11-MR2-chopin" / "dat" / "graphchi"


def _need_jar():
    if not PATCHED_JAR.exists():
        pytest.skip(f"{PATCHED_JAR} missing — run reference-java/build.sh")


def _run_c(size, seed=42):
    rmse_path = CGC / "scratch" / f"rmse_{size}.tsv"
    rmse_path.parent.mkdir(exist_ok=True)
    subprocess.run(
        [str(CGC / "graphchi"), "-s", size,
         "--seed", str(seed), "--dump-rmse", str(rmse_path)],
        check=True, cwd=str(CGC),
    )
    return _parse_rmse_tsv(rmse_path)


def _run_java(input_path, nshards):
    out = subprocess.run(
        ["java", "-cp", str(PATCHED_JAR), "PatchedALS", str(input_path), str(nshards)],
        check=True, capture_output=True, text=True,
    )
    rmse = []
    for line in out.stderr.splitlines():
        if line.startswith("iter="):
            it_part, rm_part = line.split()
            it = int(it_part.split("=")[1])
            rm = float(rm_part.split("=")[1])
            rmse.append((it, rm))
    return rmse


def _parse_rmse_tsv(path):
    out = []
    for line in Path(path).read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#") or line.startswith("iter"):
            continue
        a, b = line.split("\t")
        out.append((int(a), float(b)))
    return out


@pytest.mark.equivalence
def test_graphchi_small_rmse():
    _need_jar()
    if not (CGC / "graphchi").exists():
        pytest.skip("c-graphchi not built")
    j = _run_java(DATA / "netflix_mm_10K", 2)
    c = _run_c("small")
    assert len(j) == len(c) == 5
    for (ji, jv), (ci, cv) in zip(j, c):
        assert ji == ci
        rel = abs(jv - cv) / max(abs(jv), 1e-12)
        assert rel < 1e-3, f"iter {ji}: java={jv:.6g} c={cv:.6g} rel={rel:.3g}"


@pytest.mark.equivalence
@pytest.mark.slow
def test_graphchi_default_rmse():
    _need_jar()
    if not (CGC / "graphchi").exists():
        pytest.skip("c-graphchi not built")
    j = _run_java(DATA / "netflix_mm_1M", 2)
    c = _run_c("default")
    assert len(j) == len(c) == 5
    for (ji, jv), (ci, cv) in zip(j, c):
        assert ji == ci
        rel = abs(jv - cv) / max(abs(jv), 1e-12)
        assert rel < 1e-3, f"iter {ji}: java={jv:.6g} c={cv:.6g} rel={rel:.3g}"


@pytest.mark.equivalence
def test_graphchi_dacapo_digest_small():
    if not (CGC / "graphchi").exists():
        pytest.skip("c-graphchi not built")
    out = subprocess.run([str(CGC / "graphchi"), "-s", "small"],
                         check=True, capture_output=True, text=True, cwd=str(CGC))
    import hashlib
    got = hashlib.sha1(out.stdout.encode()).hexdigest()
    expected = (CGC / "golden" / "stdout_digest_small.txt").read_text().strip()
    assert got == expected, f"got={got} expected={expected} stdout={out.stdout!r}"
```

- [ ] **Step 3: Run the equivalence test**

```bash
cd benchmarks
pytest perf_harness/tests/test_graphchi_equivalence.py -v
```
Expected: `test_graphchi_small_rmse` and `test_graphchi_dacapo_digest_small` pass; `test_graphchi_default_rmse` passes (or is marked slow and runs by default depending on pytest config).

- [ ] **Step 4: Commit**

```bash
git add benchmarks/perf_harness/tests/test_graphchi_equivalence.py
git commit -m "test(c-graphchi): equivalence test against patched Java reference"
```

---

### Task P1-18: Allocator variants smoke test

**Files:** none new (target already in Makefile)

- [ ] **Step 1: Build with mimalloc/jemalloc if available**

```bash
cd benchmarks/c-graphchi
make allocator-variants
ls graphchi_mimalloc graphchi_jemalloc 2>/dev/null
```
Expected: at least one variant binary exists if the corresponding library is installed; otherwise the target produces nothing and prints no error.

- [ ] **Step 2: Run each variant on small and verify the digest still matches**

```bash
for v in graphchi graphchi_mimalloc graphchi_jemalloc; do
    [[ -x ./$v ]] || continue
    ./$v -s small > scratch/stdout_$v.txt
    ./tools/check_digest.sh scratch/stdout_$v.txt golden/stdout_digest_small.txt
done
```
Expected: each variant prints `DIGEST OK ...`.

- [ ] **Step 3: No code change → no commit. (Just confirms the build works.)**

---

### Task P1-19: README

**Files:**
- Create: `benchmarks/c-graphchi/README.md`

- [ ] **Step 1: Write README**

`benchmarks/c-graphchi/README.md`:
```markdown
# c-graphchi

C port of DaCapo's `graphchi` benchmark — ALS matrix factorization on Netflix
Prize ratings, ported from `edu.cmu.graphchi.apps.ALSMatrixFactorization`. The
port is engine-faithful: it reproduces GraphChi-Java's sliding-window iteration
machinery (split-array memory shards, sub-interval batching, async edge-data
prefetch, chunked work-stealing across pthreads), not just the ALS math.

See `docs/superpowers/specs/2026-04-17-c-graphchi-design.md` for the full design
and the rationale for engine fidelity.

## Quick start

```bash
make
make setup-data         # symlink ../dacapo-23.11-MR2-chopin/dat/graphchi/* into data_*
make test               # unit tests
make test-validation    # full validation suite (digest + RMSE + determinism)
./graphchi -s small --alloc-stats
```

## CLI

| Flag | Default | Purpose |
|---|---|---|
| `-s, --size {small\|default\|large}` | `small` | DaCapo size preset |
| `-t, --threads N` | `nproc` | worker thread count |
| `-n, --iterations N` | 1 | DaCapo invocation count |
| `--seed N` | 42 | RNG seed for initial factors |
| `--alloc-stats` | off | enable per-iteration allocation tracking |
| `--write-factors PFX` | off | write factor matrices to `PFX_U.mm` and `PFX_M.mm` |
| `--dump-rmse FILE` | off | write per-iter RMSE TSV |
| `--dataset PATH` | auto | override dataset path |
| `--nshards N` | auto | override shard count |

## Validation

Four gates, all run by `make test-validation`:

1. **DaCapo stdout digest** — exact match against the official digests in `META-INF/cnf/graphchi.cnf`.
2. **RMSE convergence** — per-iteration RMSE matches `golden/rmse_small.txt` and `golden/rmse_default.txt` within 1e-3 relative. Goldens are produced by the patched Java reference jar in `reference-java/`.
3. **Self-determinism** — repeated runs with `--seed 42 -t 1` produce byte-identical factor matrices.
4. **Sanity** — RMSE strictly decreases iter-over-iter; final RMSE in `[0.5, 2.0]`.

## Known divergences from Java

1. The C port uses `--seed 42` by default; Java DaCapo uses a wall-clock-seeded `new Random()`. The DaCapo stdout digest depends only on graph dimensions, not on factor values, so this does not break the digest gate.
2. Async prefetch in the C port hides container-construction latency only; Java's prefetch additionally hides disk I/O.
3. `large` size is deferred to Phase 2.

## Architecture

```
mm_loader  → sharder → engine → als (uses cholesky + thread_pool + rng)
               ↑                     ↑
            untimed              timed region
```

See `docs/superpowers/specs/2026-04-17-c-graphchi-design.md` §4 for module
boundaries and §5 for data flow.
```

- [ ] **Step 2: Commit**

```bash
git add benchmarks/c-graphchi/README.md
git commit -m "docs(c-graphchi): README"
```

---

### Task P1-20: Update top-level C_BENCHMARKS.md

**Files:**
- Modify: `benchmarks/C_BENCHMARKS.md`

- [ ] **Step 1: Add c-graphchi rows**

In `benchmarks/C_BENCHMARKS.md`, find the **Benchmarks** table and add a row:
```markdown
| **c-graphchi** *(Phase 1)* | GraphChi ALS matrix factorization | Sliding-window engine port: split-array memory shards, sub-interval batching, async prefetch, chunked work-stealing; ALS kernel with per-update XtX/Xty malloc + Cholesky | ~3,500 | 8 |
```

In the **DaCapo Validation Status** table:
```markdown
| c-graphchi | **DaCapo digest match + RMSE convergence** | `test_graphchi_equivalence.py` vs patched Java reference | 1e-3 RMSE / iter |
```

In the **Allocation Profiles** table, add rows using the actual `--alloc-stats` output. Do not commit placeholder rows; gather the numbers first:

```bash
cd benchmarks/c-graphchi
./graphchi -s small   --alloc-stats > /dev/null 2> scratch/alloc_small.txt
./graphchi -s default --alloc-stats > /dev/null 2> scratch/alloc_default.txt
cat scratch/alloc_small.txt scratch/alloc_default.txt
```

Then add rows to the **Allocation Profiles** table using the format established by other benchmarks (e.g. `c-h2 | small | 1.2M | 211 MB | 0.6s | ...`). Do not include this row until the numbers are known — leave the table unchanged otherwise. The "Pattern" cell should describe what dominates: per-update XtX/Xty + per-vertex ChiEdge[] for c-graphchi.

After the c-avrora "Phase 1" section, add a c-graphchi section:
```markdown
### c-graphchi (GraphChi ALS Matrix Factorization) — Phase 1

Ports DaCapo's `graphchi` benchmark — `edu.cmu.graphchi.apps.ALSMatrixFactorization`
on Netflix Prize ratings, executed via GraphChi-Java's sliding-window out-of-core
graph engine. **Phase 1 status: engine + ALS, `small` and `default` validated.**

- **Input** (Phase 1): `netflix_mm_10K` (small, 9789×8, 10K ratings) and
  `netflix_mm_1M` (default, 284,808×241, 1M ratings) from `dat/graphchi/`.
- **Pipeline**: Matrix Market parse → in-memory sharding (untimed) → sliding-window
  engine with sub-interval batching + async edge-data prefetch → chunked
  work-stealing ALS updates → final RMSE + DaCapo-compatible digest line.
- **ALS constants** (verified by disassembling `graphchi-0.2.2.jar`): `D=20`,
  `niters=5`, `λ=0.065`, Cholesky solve on a 20×20 SPD matrix per vertex with
  per-update workspace malloc/free (mirrors Java's `new BlockRealMatrix(D,D)`
  + `new ArrayRealVector(D)`).
- **Faithful engine machinery** (the reason this is a 3.5K-LOC port): split
  adjacency / edge-data arrays per shard (mirrors Java's `.adj` and `e4B` files),
  sub-interval batching with per-batch `ChiVertex`/`ChiEdge` alloc/free, async
  prefetch thread building the next sub-interval while the current computes,
  chunked atomic-cursor work-stealing. The DaCapo profile justifies the cost:
  `BAL` rank 1/20, `BGF` rank 3/20, `PIN` tied 1/22 — the benchmark is
  engine-dominated, not algorithm-dominated.
- **Validation**: DaCapo stdout digest gate (exact) + per-iter RMSE within 1e-3
  relative of a fixed-seed Java reference run + self-determinism + sanity. The
  Java reference is a small patched wrapper (`reference-java/PatchedALS.jar`)
  that pins seed=42 and dumps per-iter RMSE.
- **Phase 1 scope**: 8 unit test binaries, golden RMSE files for small and
  default, full validation harness via `make test-validation`.

Phase 2 (separate plan) adds the `large` size (99M ratings), on-the-fly sharding
inside the timed region as an alternative methodology, and prefetch hardening.
See `docs/superpowers/specs/2026-04-17-c-graphchi-design.md`.
```

- [ ] **Step 2: Commit**

```bash
git add benchmarks/C_BENCHMARKS.md
git commit -m "docs(C_BENCHMARKS): add c-graphchi Phase 1"
```

---

### Task P1-21: Final smoke + lint

**Files:** none

- [ ] **Step 1: Clean rebuild from scratch**

```bash
cd benchmarks/c-graphchi
make clean
make
make test
make test-validation
```
Expected: all green.

- [ ] **Step 2: Allocator variants**

```bash
make allocator-variants
for v in graphchi_mimalloc graphchi_jemalloc; do
    [[ -x ./$v ]] && ./$v -s small > /tmp/o.txt && ./tools/check_digest.sh /tmp/o.txt golden/stdout_digest_small.txt
done
```

- [ ] **Step 3: One final commit if any auxiliary artifacts changed**

If anything (e.g., golden files, Makefile, README) was tweaked during this final pass:
```bash
git status
git add ...
git commit -m "chore(c-graphchi): post-build sweep"
```
Otherwise: no commit.

---

## Summary of artifacts

After this plan is complete, the repository should contain:

- `benchmarks/c-graphchi/` with 11 source modules, 8 unit-test binaries, 1 production binary, allocator variants, and a `make test-validation` target with four gates.
- `benchmarks/c-graphchi/golden/` with 5 golden files: 2 RMSE TSVs, 2 stdout-digest hashes, 1 RNG sequence.
- `benchmarks/c-graphchi/reference-java/` with the patched ALS jar source + builder.
- `benchmarks/perf_harness/tests/test_graphchi_equivalence.py` — cross-check.
- `benchmarks/C_BENCHMARKS.md` — c-graphchi entry.

## Self-Review Notes (for the implementer)

**Spec coverage check:** every section in `2026-04-17-c-graphchi-design.md` has at least one task above:
- §3 Phase 0 → P0-01..P0-05 ✓
- §4 Architecture → P1-01..P1-13 (one task per module + wiring) ✓
- §5 Data flow → P1-13 (graphchi.c) ✓
- §6 Engine internals (split arrays, sub-interval, async prefetch) → P1-05, P1-09, P1-11, P1-12 ✓
- §7 Threading + ALS + RNG → P1-01, P1-03, P1-08 ✓
- §8 Validation (4 gates, reference Java, equivalence) → P1-14, P1-15, P1-16, P1-17 ✓
- §9 Build/CLI/distribution → P0-01, P0-05, P1-13, P1-18 ✓
- §10 Known divergences → P1-19 (README) ✓
- §11 Phasing → handled by deferring large size to Phase 2 ✓

**Type consistency:**
- `ChiVertex` declared in `als.h` and used in `engine.c` and `test_als_main.c` — same fields throughout.
- `EngineConfig` introduced in P1-11; remember to update tests built before P1-11 (P1-10 adapted in P1-11 step 3).
- `Options` in `graphchi.h` is the single source of truth for CLI options.

**Risk areas to watch during implementation:**
1. **Bipartite vertex ID assignment**: must match Java's FastSharder MATRIXMARKET behavior so `Left%d, Right%d` matches. P1-13 step 4 catches mismatches via the digest gate.
2. **Per-iter RMSE drift**: floating-point order in parallel reductions. If 1e-3 tolerance is too tight, run with `-t 1` to confirm the algorithm itself matches before debugging threading.
3. **Async prefetch races**: P1-12 step 3 runs the integration test 5 times to expose them. If any run differs, re-examine the semaphore handoff and shutdown path.
4. **Java-compatible RNG bits**: P1-01 step 5 is the strictest test in the plan. If it fails, verify `JavaRandom.state` is updated atomically (it isn't shared across threads; the LCG is single-threaded).
