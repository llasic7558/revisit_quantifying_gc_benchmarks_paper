CC ?= gcc

# Optional libxslt compatibility backend. The binary still builds without these
# libraries; --engine libxslt reports unsupported in that configuration.
HAS_LIBXSLT := $(shell pkg-config --exists libxml-2.0 libxslt 2>/dev/null && echo yes)
ifeq ($(HAS_LIBXSLT),yes)
LIBXSLT_CFLAGS := -DHAVE_LIBXSLT $(shell pkg-config --cflags libxml-2.0 libxslt)
LIBXSLT_LIBS := $(shell pkg-config --libs libxml-2.0 libxslt)
else
LIBXSLT_CFLAGS :=
LIBXSLT_LIBS :=
endif

CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic $(LIBXSLT_CFLAGS)
LDFLAGS = -lpthread -lm $(LIBXSLT_LIBS)

SRCS = xalan.c xml_parser.c xsl_parser.c xsl_transform.c xml_serialize.c xpath.c xalan_libxslt.c alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = xalan

AT = alloc_track.c

TESTS = test_xml_parser_main test_xsl_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += xalan_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += xalan_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += xalan_jemalloc
endif

.PHONY: all clean test allocator-variants setup-data

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c xalan.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Test targets
test_xml_parser_main: test_xml_parser_main.c xml_parser.c $(AT) xalan.h
	$(CC) $(CFLAGS) -o $@ test_xml_parser_main.c xml_parser.c $(AT) $(LDFLAGS)

test_xsl_main: test_xsl_main.c xml_parser.c xsl_parser.c xsl_transform.c xml_serialize.c xpath.c $(AT) xalan.h
	$(CC) $(CFLAGS) -o $@ test_xsl_main.c xml_parser.c xsl_parser.c xsl_transform.c xml_serialize.c xpath.c $(AT) $(LDFLAGS)

test: $(TESTS)
	@echo "=== Running tests ==="
	@fail=0; \
	for t in $(TESTS); do \
		echo "--- $$t ---"; \
		./$$t || fail=1; \
	done; \
	if [ $$fail -eq 0 ]; then echo "=== ALL TESTS PASSED ==="; \
	else echo "=== SOME TESTS FAILED ==="; exit 1; fi

DACAPO_DATA = ../dacapo-23.11-MR2-chopin/dat/xalan

setup-data:
	@mkdir -p data
	@if [ -d "$(DACAPO_DATA)" ]; then \
		cp $(DACAPO_DATA)/*.xml $(DACAPO_DATA)/*.xsl data/; \
		echo "Copied XML and XSL files to data/"; \
	else \
		echo "ERROR: DaCapo xalan data not found at $(DACAPO_DATA)"; \
		exit 1; \
	fi

# Allocator variant binaries
xalan_tcmalloc: $(SRCS) xalan.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal) $(LDFLAGS)

xalan_mimalloc: $(SRCS) xalan.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

xalan_jemalloc: $(SRCS) xalan.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) xalan_tcmalloc xalan_mimalloc xalan_jemalloc

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),xalan_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),xalan_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),xalan_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),xalan_$(o)_asan)
ASAN_CORRECTNESS  = xalan_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for xalan: $(words $(OPT_BINS)) binaries"

xalan_O%_glibc: $(SRCS) xalan.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(LIBXSLT_CFLAGS) -o $@ $(SRCS) $(LDFLAGS)

xalan_O%_mimalloc: $(SRCS) xalan.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(LIBXSLT_CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

xalan_O%_jemalloc: $(SRCS) xalan.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(LIBXSLT_CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

xalan_O%_asan: $(SRCS) xalan.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall $(LIBXSLT_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

xalan_asan_correctness: $(SRCS) xalan.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall $(LIBXSLT_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
