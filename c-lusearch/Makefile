CC ?= gcc

# ICU4C for Unicode-aware query lowercasing
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  ICU_PREFIX := $(shell brew --prefix icu4c 2>/dev/null)
  ICU_CFLAGS := $(if $(ICU_PREFIX),-I$(ICU_PREFIX)/include,)
  ICU_LDFLAGS := $(if $(ICU_PREFIX),-L$(ICU_PREFIX)/lib,) -licuuc -licudata -licui18n
else
  ICU_CFLAGS := $(shell pkg-config --cflags icu-uc icu-i18n 2>/dev/null)
  ICU_LDFLAGS := $(shell pkg-config --libs icu-uc icu-i18n 2>/dev/null)
endif

CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic $(ICU_CFLAGS)
LDFLAGS = -lpthread -lm $(ICU_LDFLAGS)

SRCS = lusearch.c index_reader.c searcher.c query.c norms.c alloc_track.c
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

test_index_reader_main: test_index_reader_main.c index_reader.c norms.c $(AT) lusearch.h
	$(CC) $(CFLAGS) -o $@ test_index_reader_main.c index_reader.c norms.c $(AT) $(LDFLAGS)

test_searcher_main: test_searcher_main.c searcher.c index_reader.c norms.c $(AT) lusearch.h
	$(CC) $(CFLAGS) -o $@ test_searcher_main.c searcher.c index_reader.c norms.c $(AT) $(LDFLAGS)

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

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) lusearch_tcmalloc lusearch_mimalloc lusearch_jemalloc

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# Default binaries (./lusearch, ./lusearch_mimalloc, ./lusearch_jemalloc) are
# kept by the existing rules; this target adds the explicit O0/O1/O3 crosses
# plus ASan binaries.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_asan)
ASAN_CORRECTNESS  = lusearch_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for lusearch: $(words $(OPT_BINS)) binaries"

# Pattern: lusearch_O<N>_glibc
lusearch_O%_glibc: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS)

lusearch_O%_mimalloc: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

lusearch_O%_jemalloc: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

# ASan perf-axis: same opt level as the cell, plain glibc, fsanitize=address
lusearch_O%_asan: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

# ASan correctness: -O1 -g, slower but better diagnostics
lusearch_asan_correctness: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
