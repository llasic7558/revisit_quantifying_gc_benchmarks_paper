CC ?= gcc
PYTHON ?= python3
CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic
LDFLAGS =

SRCS = pmd.c file_scanner.c java_lexer.c rule_engine.c reporter.c alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = pmd
TESTS = test_scanner_main test_rules_main
GOLDEN_TEST = test_small_golden.py
GOLDEN_REPORT = golden/pmd-small-report.txt
FULL_CHECK = check_full_behavior.py

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += pmd_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += pmd_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += pmd_jemalloc
endif

.PHONY: all clean test test-golden check-full allocator-variants

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c pmd.h
	$(CC) $(CFLAGS) -c -o $@ $<

test_scanner_main: test_scanner_main.c file_scanner.c java_lexer.c alloc_track.c pmd.h
	$(CC) $(CFLAGS) -o $@ test_scanner_main.c file_scanner.c java_lexer.c alloc_track.c

test_rules_main: test_rules_main.c file_scanner.c java_lexer.c rule_engine.c reporter.c alloc_track.c pmd.h
	$(CC) $(CFLAGS) -o $@ test_rules_main.c file_scanner.c java_lexer.c rule_engine.c reporter.c alloc_track.c

test-golden: $(TARGET) $(GOLDEN_TEST) $(GOLDEN_REPORT)
	@$(PYTHON) ./$(GOLDEN_TEST)

check-full: $(TARGET) $(FULL_CHECK)
	@$(PYTHON) ./$(FULL_CHECK)

test: $(TESTS) $(TARGET) $(GOLDEN_TEST) $(GOLDEN_REPORT)
	@echo "=== Running tests ==="
	@./test_scanner_main
	@./test_rules_main
	@$(PYTHON) ./$(GOLDEN_TEST)
	@echo "=== ALL TESTS PASSED ==="

# Allocator variant binaries
pmd_tcmalloc: $(SRCS) pmd.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal)

pmd_mimalloc: $(SRCS) pmd.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc)

pmd_jemalloc: $(SRCS) pmd.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc)

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) pmd_tcmalloc pmd_mimalloc pmd_jemalloc pmd-report.txt
	rm -rf __pycache__

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),pmd_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),pmd_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),pmd_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),pmd_$(o)_asan)
ASAN_CORRECTNESS  = pmd_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for pmd: $(words $(OPT_BINS)) binaries"

pmd_O%_glibc: $(SRCS) pmd.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall -o $@ $(SRCS) $(LDFLAGS)

pmd_O%_mimalloc: $(SRCS) pmd.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

pmd_O%_jemalloc: $(SRCS) pmd.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

pmd_O%_asan: $(SRCS) pmd.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

pmd_asan_correctness: $(SRCS) pmd.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
