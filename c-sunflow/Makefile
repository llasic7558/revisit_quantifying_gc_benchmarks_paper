CC ?= gcc
CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lpthread -lm

SRCS = sunflow.c math3d.c scene.c bvh.c render.c teapot_data.c alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = sunflow

AT = alloc_track.c

TESTS = test_math3d_main test_bvh_main test_render_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += sunflow_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += sunflow_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += sunflow_jemalloc
endif

.PHONY: all clean test allocator-variants

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c sunflow.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Test targets
test_math3d_main: test_math3d_main.c math3d.c $(AT) sunflow.h
	$(CC) $(CFLAGS) -o $@ test_math3d_main.c math3d.c $(AT) $(LDFLAGS)

test_bvh_main: test_bvh_main.c bvh.c math3d.c teapot_data.c scene.c $(AT) sunflow.h
	$(CC) $(CFLAGS) -o $@ test_bvh_main.c bvh.c math3d.c teapot_data.c scene.c $(AT) $(LDFLAGS)

test_render_main: test_render_main.c render.c bvh.c math3d.c teapot_data.c scene.c $(AT) sunflow.h
	$(CC) $(CFLAGS) -o $@ test_render_main.c render.c bvh.c math3d.c teapot_data.c scene.c $(AT) $(LDFLAGS)

test: $(TESTS)
	@echo "=== Running tests ==="
	@fail=0; \
	for t in $(TESTS); do \
		echo "--- $$t ---"; \
		./$$t || fail=1; \
	done; \
	if [ $$fail -eq 0 ]; then echo "=== ALL TESTS PASSED ==="; \
	else echo "=== SOME TESTS FAILED ==="; exit 1; fi

# Allocator variant binaries
sunflow_tcmalloc: $(SRCS) sunflow.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal) $(LDFLAGS)

sunflow_mimalloc: $(SRCS) sunflow.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

sunflow_jemalloc: $(SRCS) sunflow.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) sunflow_tcmalloc sunflow_mimalloc sunflow_jemalloc

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),sunflow_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),sunflow_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),sunflow_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),sunflow_$(o)_asan)
ASAN_CORRECTNESS  = sunflow_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for sunflow: $(words $(OPT_BINS)) binaries"

sunflow_O%_glibc: $(SRCS) sunflow.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall -o $@ $(SRCS) $(LDFLAGS)

sunflow_O%_mimalloc: $(SRCS) sunflow.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

sunflow_O%_jemalloc: $(SRCS) sunflow.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

sunflow_O%_asan: $(SRCS) sunflow.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

sunflow_asan_correctness: $(SRCS) sunflow.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
