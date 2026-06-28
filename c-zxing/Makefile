CC ?= gcc
CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lpthread -lm

AZTEC_SRCS = aztec/aztec_detector.c aztec/aztec_decoder.c
MAXICODE_SRCS = maxicode/maxicode_reader.c maxicode/maxicode_decoder.c
# The multi/ module is added in Phase 5 Task 3; the single-result fallback
# lives in multi_format_reader.c until then.
MULTI_SRCS =

# Format decoders + 1D detector shared by zxing and the integration tests.
DECODER_SRCS = detector_1d.c \
       decode_upc_ean.c decode_code128.c decode_code39.c decode_code93.c \
       decode_codabar.c decode_itf.c decode_rss.c \
       decode_qr.c decode_datamatrix.c decode_aztec.c $(AZTEC_SRCS) \
       decode_pdf417.c decode_maxicode.c $(MAXICODE_SRCS)

SRCS = zxing.c image_loader.c binarizer.c bit_matrix.c reed_solomon.c \
       multi_format_reader.c $(MULTI_SRCS) $(DECODER_SRCS) \
       alloc_track.c
OBJS = $(SRCS:.c=.o)
TARGET = zxing

AT = alloc_track.c
COMMON = bit_matrix.c binarizer.c image_loader.c reed_solomon.c $(AT)

TESTS = test_bit_matrix_main test_binarizer_main test_image_loader_main \
        test_reed_solomon_main test_1d_decode_main test_2d_decode_main \
        test_multi_main

# Allocator detection
HAS_TCMALLOC := $(shell pkg-config --exists libtcmalloc_minimal 2>/dev/null && echo yes)
HAS_MIMALLOC := $(shell pkg-config --exists mimalloc 2>/dev/null && echo yes)
HAS_JEMALLOC := $(shell pkg-config --exists jemalloc 2>/dev/null && echo yes)

ALLOC_TARGETS = $(TARGET)
ifeq ($(HAS_TCMALLOC),yes)
ALLOC_TARGETS += zxing_tcmalloc
endif
ifeq ($(HAS_MIMALLOC),yes)
ALLOC_TARGETS += zxing_mimalloc
endif
ifeq ($(HAS_JEMALLOC),yes)
ALLOC_TARGETS += zxing_jemalloc
endif

.PHONY: all clean test test-equivalence test-fidelity test-binarizer allocator-variants

all: $(TARGET)

allocator-variants: $(ALLOC_TARGETS)
	@echo "Built allocator variants: $(ALLOC_TARGETS)"

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c zxing.h
	$(CC) $(CFLAGS) -c -o $@ $<

image_loader.o: image_loader.c zxing.h stb_image.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Test targets
test_bit_matrix_main: test_bit_matrix_main.c bit_matrix.c $(AT) zxing.h
	$(CC) $(CFLAGS) -o $@ test_bit_matrix_main.c bit_matrix.c $(AT) $(LDFLAGS)

test_image_loader_main: test_image_loader_main.c image_loader.c $(AT) zxing.h stb_image.h
	$(CC) $(CFLAGS) -o $@ test_image_loader_main.c image_loader.c $(AT) $(LDFLAGS)

test_binarizer_main: test_binarizer_main.c binarizer.c bit_matrix.c image_loader.c $(AT) zxing.h stb_image.h
	$(CC) $(CFLAGS) -o $@ test_binarizer_main.c binarizer.c bit_matrix.c image_loader.c $(AT) $(LDFLAGS)

test_reed_solomon_main: test_reed_solomon_main.c reed_solomon.c $(AT) zxing.h
	$(CC) $(CFLAGS) -o $@ test_reed_solomon_main.c reed_solomon.c $(AT) $(LDFLAGS)

test_1d_decode_main: test_1d_decode_main.c detector_1d.c decode_upc_ean.c decode_code128.c decode_code39.c decode_code93.c decode_codabar.c decode_itf.c decode_rss.c $(COMMON) zxing.h stb_image.h
	$(CC) $(CFLAGS) -o $@ test_1d_decode_main.c detector_1d.c decode_upc_ean.c decode_code128.c decode_code39.c decode_code93.c decode_codabar.c decode_itf.c decode_rss.c $(COMMON) $(LDFLAGS)

test_2d_decode_main: test_2d_decode_main.c decode_qr.c decode_datamatrix.c decode_aztec.c $(AZTEC_SRCS) decode_pdf417.c decode_maxicode.c $(MAXICODE_SRCS) detector_1d.c decode_upc_ean.c decode_code128.c decode_code39.c decode_code93.c decode_codabar.c decode_itf.c decode_rss.c $(COMMON) zxing.h stb_image.h
	$(CC) $(CFLAGS) -o $@ test_2d_decode_main.c decode_qr.c decode_datamatrix.c decode_aztec.c $(AZTEC_SRCS) decode_pdf417.c decode_maxicode.c $(MAXICODE_SRCS) detector_1d.c decode_upc_ean.c decode_code128.c decode_code39.c decode_code93.c decode_codabar.c decode_itf.c decode_rss.c $(COMMON) $(LDFLAGS)

test_multi_main: test_multi_main.c multi_format_reader.c $(MULTI_SRCS) $(DECODER_SRCS) $(COMMON) zxing.h stb_image.h
	$(CC) $(CFLAGS) -o $@ test_multi_main.c multi_format_reader.c $(MULTI_SRCS) $(DECODER_SRCS) $(COMMON) $(LDFLAGS)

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
	python3 -m pytest test_zxing_equivalence.py test_zxing_workload.py -v

# Allocator variants
zxing_tcmalloc: $(SRCS) zxing.h stb_image.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libtcmalloc_minimal) -o $@ $(SRCS) $(shell pkg-config --libs libtcmalloc_minimal) $(LDFLAGS)

zxing_mimalloc: $(SRCS) zxing.h stb_image.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

zxing_jemalloc: $(SRCS) zxing.h stb_image.h
	$(CC) $(CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) zxing_tcmalloc zxing_mimalloc zxing_jemalloc

# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),zxing_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),zxing_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),zxing_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),zxing_$(o)_asan)
ASAN_CORRECTNESS  = zxing_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants clean-opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for zxing: $(words $(OPT_BINS)) binaries"

zxing_O%_glibc: $(SRCS) zxing.h stb_image.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall -o $@ $(SRCS) $(LDFLAGS)

zxing_O%_mimalloc: $(SRCS) zxing.h stb_image.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

zxing_O%_jemalloc: $(SRCS) zxing.h stb_image.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

zxing_O%_asan: $(SRCS) zxing.h stb_image.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

zxing_asan_correctness: $(SRCS) zxing.h stb_image.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)

# Fidelity gates for default-size parity (phase 0 infrastructure).
# Verifies C-zxing output against frozen Java oracle (golden TSVs) and
# DaCapo digest. During phase 0, per-image diffs and default digest are
# expected to report mismatches; the target still exits 0 so CI doesn't
# block phase-0 merges. Phase 7 will flip these into hard failures.
test-fidelity: $(TARGET)
	@set -e; \
	cd tools && python3 -m pytest test_oracle_format.py -v; \
	cd ..; \
	./zxing -s small   --emit-oracle-tsv /tmp/c_small_fid.tsv   >/dev/null; \
	./zxing -s default --emit-oracle-tsv /tmp/c_default_fid.tsv >/dev/null; \
	python3 tools/validate_per_image.py --java golden/small-oracle.tsv   --c /tmp/c_small_fid.tsv   || echo "[small] per-image mismatches"; \
	python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_default_fid.tsv || echo "[default] per-image mismatches"; \
	tools/verify_digest.sh small   || echo "[small] digest mismatch"; \
	tools/verify_digest.sh default || echo "[default] digest mismatch"; \
	rm -f /tmp/c_small_fid.tsv /tmp/c_default_fid.tsv

test-binarizer: $(TARGET)
	@python3 tools/compare_binarizer.py
