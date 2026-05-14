# c-fop Makefile — Phase 1 skeleton.
# Builds a single `fop` binary plus per-module unit-test binaries.
# Phases 2+ add additional modules and targets.

CC       ?= cc
CFLAGS   ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes
LDFLAGS  ?=
LDLIBS   ?= -lm -lpthread

# Phase 1 sources (Phase 2+ adds layout_table.c, layout_list.c, image_*.c, svg_*.c)
SRC_CORE = fop.c alloc_track.c \
           xml_parser.c \
           fo_tree.c fo_properties.c \
           layout_block.c layout_inline.c layout_page.c \
           fonts_afm.c \
           pdf_writer.c

OBJ_CORE = $(SRC_CORE:.c=.o)

# Phase 1 unit tests
TESTS = test_xml_parser_main test_fo_tree_main test_fonts_afm_main test_pdf_writer_main

DACAPO_DAT = ../dacapo-23.11-MR2-chopin/dat/fop

.PHONY: all test test-unit test-golden clean setup-data help

all: fop

# All translation units include fop.h, so rebuild when it changes.
%.o: %.c fop.h
	$(CC) $(CFLAGS) -c -o $@ $<

fop: $(OBJ_CORE)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# Implicit rule for .c -> .o uses CFLAGS automatically.

# --- Unit-test binaries ---
test_xml_parser_main: test_xml_parser_main.c xml_parser.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_fo_tree_main: test_fo_tree_main.c fo_tree.o fo_properties.o xml_parser.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_fonts_afm_main: test_fonts_afm_main.c fonts_afm.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_pdf_writer_main: test_pdf_writer_main.c pdf_writer.o layout_block.o layout_inline.o fonts_afm.o fo_tree.o fo_properties.o xml_parser.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test-unit: $(TESTS)
	@for t in $(TESTS); do echo "==> $$t"; ./$$t || exit 1; done

test-golden: fop
	./tools/check_golden.sh

test: test-unit test-golden

# Verify vendored Base14 AFMs and symlink the DaCapo data dir.
# The AFMs are committed to fonts/ as part of this task's output.
setup-data:
	@mkdir -p scratch golden
	@n=$$(ls fonts/*.afm 2>/dev/null | wc -l | tr -d ' '); \
	 if [ "$$n" -lt 14 ]; then \
	   echo "ERROR: expected >=14 AFMs in fonts/, found $$n"; \
	   echo "The Base14 AFMs should be vendored directly in fonts/ — see docs/superpowers/specs/2026-04-06-c-fop-design.md"; \
	   exit 1; \
	 fi; \
	 echo "Found $$n AFM files in fonts/."
	@if [ ! -e data ]; then ln -s $(DACAPO_DAT) data; fi
	@test -e data/helloworld.fo || { echo "ERROR: data/helloworld.fo not accessible via symlink"; exit 1; }
	@echo "setup-data complete."

clean:
	rm -f fop $(OBJ_CORE) $(TESTS)
	rm -rf scratch/*.pdf

help:
	@echo "Targets:"
	@echo "  all          Build fop binary (Phase 1)"
	@echo "  test-unit    Run all unit tests"
	@echo "  test-golden  Run byte-exact golden file check"
	@echo "  test         test-unit + test-golden"
	@echo "  setup-data   Verify vendored AFMs, symlink data/ to DaCapo fop dir"
	@echo "  clean        Remove build artifacts"
