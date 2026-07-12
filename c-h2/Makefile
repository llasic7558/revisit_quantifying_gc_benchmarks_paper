CC ?= gcc
CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic $(shell pkg-config --cflags sqlite3 2>/dev/null)
LDFLAGS = -lpthread -lm $(shell pkg-config --libs sqlite3 2>/dev/null || echo -lsqlite3)

SRCS = h2.c h2_sqlite.c btree.c schema.c transactions.c alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = h2

AT = alloc_track.c

TESTS = test_btree_main test_schema_main test_transactions_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += h2_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += h2_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += h2_jemalloc
endif

.PHONY: all clean test test-equivalence test-validation allocator-variants

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c h2.h h2_sqlite.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Test targets
test_btree_main: test_btree_main.c btree.c $(AT) h2.h
	$(CC) $(CFLAGS) -o $@ test_btree_main.c btree.c $(AT) $(LDFLAGS)

test_schema_main: test_schema_main.c schema.c btree.c $(AT) h2.h
	$(CC) $(CFLAGS) -o $@ test_schema_main.c schema.c btree.c $(AT) $(LDFLAGS)

test_transactions_main: test_transactions_main.c transactions.c schema.c btree.c $(AT) h2.h
	$(CC) $(CFLAGS) -o $@ test_transactions_main.c transactions.c schema.c btree.c $(AT) $(LDFLAGS)

test: $(TESTS)
	@echo "=== Running tests ==="
	@fail=0; \
	for t in $(TESTS); do \
		echo "--- $$t ---"; \
		./$$t || fail=1; \
	done; \
	if [ $$fail -eq 0 ]; then echo "=== ALL TESTS PASSED ==="; \
	else echo "=== SOME TESTS FAILED ==="; exit 1; fi

test-equivalence: $(TARGET)
	cd .. && pytest -q c-h2/test_h2_equivalence.py c-h2/test_h2_workload.py

test-validation: test test-equivalence

# Allocator variant binaries
h2_tcmalloc: $(SRCS) h2.h h2_sqlite.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal) $(LDFLAGS)

h2_mimalloc: $(SRCS) h2.h h2_sqlite.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

h2_jemalloc: $(SRCS) h2.h h2_sqlite.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) h2_tcmalloc h2_mimalloc h2_jemalloc

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),h2_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),h2_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),h2_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),h2_$(o)_asan)
ASAN_CORRECTNESS  = h2_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for h2: $(words $(OPT_BINS)) binaries"

h2_O%_glibc: $(SRCS) h2.h h2_sqlite.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall -o $@ $(SRCS) $(LDFLAGS)

h2_O%_mimalloc: $(SRCS) h2.h h2_sqlite.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

h2_O%_jemalloc: $(SRCS) h2.h h2_sqlite.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

h2_O%_asan: $(SRCS) h2.h h2_sqlite.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

h2_asan_correctness: $(SRCS) h2.h h2_sqlite.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
