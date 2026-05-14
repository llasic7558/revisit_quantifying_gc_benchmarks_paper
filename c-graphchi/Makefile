# c-graphchi Makefile — patterned on c-h2 / c-avrora.

CC          ?= cc
CFLAGS      ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic
LDFLAGS     ?=
LIBS        := -lpthread -lm -lz

SRCS        := graphchi.c mm_loader.c shard.c sharder.c engine.c als.c cholesky.c \
               thread_pool.c rng.c alloc_track.c chi_binary.c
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
	@mkdir -p scratch
	@echo "==> DaCapo digest gate (small)"
	./graphchi -s small | tee scratch/stdout_small.txt
	./tools/check_digest.sh scratch/stdout_small.txt golden/stdout_digest_small.txt
	@echo "==> DaCapo digest gate (default)"
	./graphchi -s default | tee scratch/stdout_default.txt
	./tools/check_digest.sh scratch/stdout_default.txt golden/stdout_digest_default.txt
	@echo "==> RMSE convergence gate (small, single-threaded for determinism)"
	./graphchi -s small --seed 42 -t 1 --dump-rmse scratch/rmse_small.tsv
	./tools/check_rmse.py scratch/rmse_small.tsv golden/rmse_small.txt --tol 1e-9
	@echo "==> RMSE convergence gate (default, single-threaded for determinism)"
	./graphchi -s default --seed 42 -t 1 --dump-rmse scratch/rmse_default.tsv
	./tools/check_rmse.py scratch/rmse_default.tsv golden/rmse_default.txt --tol 1e-9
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

clean: clean-opt-variants
	rm -f $(OBJS) $(DEPS) $(SRCS:.c=.d) $(TEST_BINS:=.o) $(TEST_BINS) graphchi $(VARIANT_BINS)
	rm -f scratch/*.tsv scratch/*.txt scratch/run*

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),graphchi_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),graphchi_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),graphchi_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),graphchi_$(o)_asan)
ASAN_CORRECTNESS  = graphchi_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAVE_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAVE_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for graphchi: $(words $(OPT_BINS)) binaries"

graphchi_O%_glibc: $(SRCS)
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall -o $@ $(SRCS) $(LDFLAGS) $(LIBS)

graphchi_O%_mimalloc: $(SRCS)
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS) $(LIBS)

graphchi_O%_jemalloc: $(SRCS)
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS) $(LIBS)

graphchi_O%_asan: $(SRCS)
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) $(LIBS) -fsanitize=address

graphchi_asan_correctness: $(SRCS)
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) $(LIBS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)

help:
	@echo "Targets:"
	@echo "  all                 build graphchi + tests"
	@echo "  test                run unit tests"
	@echo "  test-validation     run digest + RMSE + determinism gates"
	@echo "  allocator-variants  build with mimalloc/jemalloc (if pkg-config finds them)"
	@echo "  setup-data          symlink ../dacapo-23.11-MR2-chopin/dat/graphchi/* into data_*"
	@echo "  clean"

-include $(DEPS)
