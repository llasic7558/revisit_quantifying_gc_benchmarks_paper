CC ?= gcc

# ICU4C for UAX#29 tokenization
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
LDFLAGS = $(ICU_LDFLAGS)

SRCS = luindex.c index.c writer.c input.c norms.c alloc_track.c \
       lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c \
       token_stream.c std_tokenizer_impl.c std_tokenizer.c lowercase_filter.c std_analyzer.c
OBJS = $(SRCS:.c=.o)
TARGET = luindex

# Shared tracking module needed by all test drivers
AT = alloc_track.c

# Tokenization stack shared by test drivers that index documents.
TOKSTACK = std_analyzer.c std_tokenizer.c std_tokenizer_impl.c lowercase_filter.c \
           token_stream.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c \
           lucene_chars.c

# Test drivers (each has its own main)
TESTS = test_input_main test_index_main test_writer_main test_norms_main \
        test_lucene_chars_main test_char_term_attr_main test_token_stream_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += luindex_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += luindex_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += luindex_jemalloc
endif

.PHONY: all clean test test-equivalence test-tokenstream-equivalence setup-data allocator-variants index-default

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) -lm

%.o: %.c luindex.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Test targets
test_input_main: test_input_main.c input.c $(AT) luindex.h
	$(CC) $(CFLAGS) -o $@ test_input_main.c input.c $(AT)

test_index_main: test_index_main.c index.c $(TOKSTACK) $(AT) luindex.h
	$(CC) $(CFLAGS) -o $@ test_index_main.c index.c $(TOKSTACK) $(AT) $(LDFLAGS)

test_writer_main: test_writer_main.c writer.c index.c norms.c $(TOKSTACK) $(AT) luindex.h
	$(CC) $(CFLAGS) -o $@ test_writer_main.c writer.c index.c norms.c $(TOKSTACK) $(AT) $(LDFLAGS)

test_norms_main: test_norms_main.c norms.c $(AT) luindex.h
	$(CC) $(CFLAGS) -o $@ test_norms_main.c norms.c $(AT) -lm

test_lucene_chars_main: test_lucene_chars_main.c lucene_chars.c lucene_chars.h
	$(CC) $(CFLAGS) -o $@ test_lucene_chars_main.c lucene_chars.c

test_char_term_attr_main: test_char_term_attr_main.c char_term_attr.c lucene_chars.c alloc_track.c luindex.h
	$(CC) $(CFLAGS) -o $@ test_char_term_attr_main.c char_term_attr.c lucene_chars.c alloc_track.c

test_token_stream_main: test_token_stream_main.c token_stream.c char_term_attr.c lucene_chars.c offset_attr.c type_attr.c posinc_attr.c alloc_track.c luindex.h
	$(CC) $(CFLAGS) -o $@ test_token_stream_main.c token_stream.c char_term_attr.c lucene_chars.c offset_attr.c type_attr.c posinc_attr.c alloc_track.c

test_tokenstream_dump_main: test_tokenstream_dump_main.c std_tokenizer_impl.c std_tokenizer.c lowercase_filter.c std_analyzer.c token_stream.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c lucene_chars.c alloc_track.c std_tokenizer_impl_tables.h std_tokenizer_impl.h std_tokenizer.h lowercase_filter.h std_analyzer.h token_stream.h char_term_attr.h offset_attr.h type_attr.h posinc_attr.h luindex.h
	$(CC) $(CFLAGS) -o $@ test_tokenstream_dump_main.c std_tokenizer_impl.c std_tokenizer.c lowercase_filter.c std_analyzer.c token_stream.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c lucene_chars.c alloc_track.c $(LDFLAGS)

LuceneTokenStreamDumper.class: LuceneTokenStreamDumper.java
	javac -cp "lib/*" LuceneTokenStreamDumper.java

test-tokenstream-equivalence: test_tokenstream_dump_main LuceneTokenStreamDumper.class
	@python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt tso
	@python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt tsmf
	@python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt all
	@if [ -f data/enwiki-anarchism-abydos.md ]; then \
	    python3 test_tokenstream_equivalence.py data/enwiki-anarchism-abydos.md tso; \
	    python3 test_tokenstream_equivalence.py data/enwiki-anarchism-abydos.md tsmf; \
	    python3 test_tokenstream_equivalence.py data/enwiki-anarchism-abydos.md all; \
	else \
	    echo "(skipping DaCapo corpus — data/enwiki-anarchism-abydos.md not present)"; \
	fi

test: $(TESTS)
	@echo "=== Running tests ==="
	@fail=0; \
	for t in $(TESTS); do \
		echo "--- $$t ---"; \
		./$$t || fail=1; \
	done; \
	if [ $$fail -eq 0 ]; then echo "=== ALL TESTS PASSED ==="; \
	else echo "=== SOME TESTS FAILED ==="; exit 1; fi

test-equivalence:
	@echo "=== Running behavioral equivalence validation ==="
	@../validate_equivalence.sh

index-default: $(TARGET)
	./luindex -s default --output index-default

DACAPO_DATA = ../dacapo-23.11-MR2-chopin/dat/luindex

setup-data:
	@mkdir -p data
	@found=0; \
	for f in enwiki-anarchism-abydos.md enwiki-abydos-copleston.md enwiki-1.txt enwiki-2.txt; do \
		if [ -f "$(DACAPO_DATA)/$$f" ]; then \
			cp "$(DACAPO_DATA)/$$f" data/; \
			found=$$((found + 1)); \
		fi; \
	done; \
	echo "Copied $$found data files to data/"

# Allocator variant binaries
luindex_tcmalloc: $(SRCS) luindex.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal) $(LDFLAGS)

luindex_mimalloc: $(SRCS) luindex.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

luindex_jemalloc: $(SRCS) luindex.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) luindex_tcmalloc luindex_mimalloc luindex_jemalloc

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),luindex_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),luindex_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),luindex_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),luindex_$(o)_asan)
ASAN_CORRECTNESS  = luindex_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for luindex: $(words $(OPT_BINS)) binaries"

luindex_O%_glibc: $(SRCS) luindex.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS)

luindex_O%_mimalloc: $(SRCS) luindex.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

luindex_O%_jemalloc: $(SRCS) luindex.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

luindex_O%_asan: $(SRCS) luindex.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

luindex_asan_correctness: $(SRCS) luindex.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
