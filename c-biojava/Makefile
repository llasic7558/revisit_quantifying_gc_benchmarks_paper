CC ?= gcc

CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lm

SRCS = biojava.c fasta.c properties.c constraints.c formatter.c alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = biojava

AT = alloc_track.c

TESTS = test_fasta_main test_properties_main test_formatter_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += biojava_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += biojava_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += biojava_jemalloc
endif

DACAPO_JAR  = ../dacapo-23.11-MR2-chopin.jar
DACAPO_DAT  = ../dacapo-23.11-MR2-chopin/dat/biojava
BIOJAVA_JAR = ../dacapo-23.11-MR2-chopin/jar/biojava/AAProperties-jar-with-dependencies.jar

.PHONY: all clean test test-unit test-equivalence setup-data allocator-variants \
        regenerate-constraints generate-goldens

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c biojava.h
	$(CC) $(CFLAGS) -c -o $@ $<

biojava_mimalloc: $(SRCS) biojava.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDFLAGS) $(shell pkg-config --libs mimalloc)
biojava_jemalloc: $(SRCS) biojava.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDFLAGS) $(shell pkg-config --libs jemalloc)
biojava_tcmalloc: $(SRCS) biojava.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDFLAGS) $(shell pkg-config --libs libtcmalloc_minimal)

# Test binaries
test_fasta_main: test_fasta_main.c fasta.c constraints.c $(AT) biojava.h
	$(CC) $(CFLAGS) -o $@ test_fasta_main.c fasta.c constraints.c $(AT) $(LDFLAGS)

test_properties_main: test_properties_main.c properties.c constraints.c $(AT) biojava.h
	$(CC) $(CFLAGS) -o $@ test_properties_main.c properties.c constraints.c $(AT) $(LDFLAGS)

test_formatter_main: test_formatter_main.c formatter.c $(AT) biojava.h
	$(CC) $(CFLAGS) -o $@ test_formatter_main.c formatter.c $(AT) $(LDFLAGS)

test-unit: $(TESTS)
	@set -e; for t in $(TESTS); do echo "=== $$t ==="; ./$$t; done

test-equivalence: $(TARGET)
	pytest test_biojava_equivalence.py -v

test: test-unit

setup-data:
	@mkdir -p data
	@for f in PF00104_small.fasta human_assoc_gold_strains_gg16S_aligned.fasta slice_28f_519R_gg_norm_tax.fasta; do \
	    src="../../dacapo-23.11-MR2-chopin/dat/biojava/$$f"; \
	    abs="$(DACAPO_DAT)/$$f"; \
	    if [ -f "$$abs" ]; then \
	        ln -sf "$$src" "data/$$f"; \
	        echo "Linked data/$$f"; \
	    else \
	        echo "WARNING: $$abs not found"; \
	    fi; \
	done

regenerate-constraints:
	javac -cp "$(BIOJAVA_JAR)" ExtractConstraints.java
	java  -cp ".:$(BIOJAVA_JAR)" ExtractConstraints h > constraints.h
	java  -cp ".:$(BIOJAVA_JAR)" ExtractConstraints c > constraints.c
	@echo "Regenerated constraints.h and constraints.c"

generate-goldens: setup-data
	@mkdir -p golden
	@for size in small default large; do \
	    case $$size in \
	        small)   input="data/PF00104_small.fasta";; \
	        default) input="data/human_assoc_gold_strains_gg16S_aligned.fasta";; \
	        large)   input="data/slice_28f_519R_gg_norm_tax.fasta";; \
	    esac; \
	    echo "Generating golden for $$size..."; \
	    java -jar "$(BIOJAVA_JAR)" -i "$$input" -o "golden/biojava_$$size.out" -a; \
	done
	gzip -f golden/biojava_large.out

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) biojava_mimalloc biojava_jemalloc biojava_tcmalloc $(TESTS) *.class

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),biojava_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),biojava_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),biojava_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),biojava_$(o)_asan)
ASAN_CORRECTNESS  = biojava_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for biojava: $(words $(OPT_BINS)) binaries"

biojava_O%_glibc: $(SRCS) biojava.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall -o $@ $(SRCS) $(LDFLAGS)

biojava_O%_mimalloc: $(SRCS) biojava.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

biojava_O%_jemalloc: $(SRCS) biojava.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

biojava_O%_asan: $(SRCS) biojava.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

biojava_asan_correctness: $(SRCS) biojava.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
