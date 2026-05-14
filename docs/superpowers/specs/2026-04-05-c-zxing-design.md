# c-zxing: C Implementation of ZXing Barcode Decoder Benchmark

**Date:** 2026-04-05
**Status:** Approved
**Purpose:** C port of DaCapo's ZXing barcode decoding benchmark for GC vs explicit MM comparison

## Overview

Full C implementation of ZXing's multi-format barcode decoder matching the DaCapo benchmark workload. Recursively scans a directory for JPEG/PNG images, converts each to grayscale, applies adaptive binarization, tries all 16 barcode formats, and reports decoded text. Validates output against Java ZXing for behavioral equivalence.

This serves as a ground-truth explicit memory management baseline alongside the Oracle GC approach.

## Scope

**All 16 barcode formats** supported by ZXing's default hint set:

| Category | Formats |
|----------|---------|
| 1D Product | UPC-A, UPC-E, EAN-13, EAN-8 |
| 1D Industrial | Code 39, Code 93, Code 128, Codabar, ITF |
| 1D RSS/GS1 | RSS-14, RSS Expanded |
| 2D | QR Code, Data Matrix, Aztec, PDF417, MaxiCode |

**Sizes:**
- `small`: 22 images in `dat/zxing/benchmark/` (Java decodes 18/22 = 81%)
- `default`: ~1,254 images in `dat/zxing/` (full recursive scan)

## Project Structure

```
c-zxing/
├── zxing.h                     # Public types: BitMatrix, BitArray, LuminanceSource, Result, enums
├── zxing.c                     # Main: CLI, recursive dir scan, iteration loop, threading
├── image_loader.c              # stb_image wrapper → grayscale uint8_t[w*h]
├── binarizer.c                 # HybridBinarizer: adaptive 8x8 block thresholding → BitMatrix
├── bit_matrix.c                # BitMatrix/BitArray: get, set, flip, rotate, mirror, row extraction
├── reed_solomon.c              # GF(256) Reed-Solomon ECC (shared by QR, DataMatrix, Aztec)
├── detector_1d.c               # 1D row scanning: middle-out rows, run-length pattern matching
├── decode_upc_ean.c            # UPC-A, UPC-E, EAN-13, EAN-8
├── decode_code128.c            # Code 128 (A/B/C code sets)
├── decode_code39.c             # Code 39
├── decode_code93.c             # Code 93
├── decode_codabar.c            # Codabar (NW-7)
├── decode_itf.c                # Interleaved 2 of 5
├── decode_rss.c                # RSS-14 and RSS Expanded (GS1 DataBar)
├── decode_qr.c                 # QR Code: finder, alignment, version, mask, modes, RS
├── decode_datamatrix.c         # Data Matrix: L-finder, ECC200, data decode
├── decode_aztec.c              # Aztec: bullseye, mode message, layers, RS
├── decode_pdf417.c             # PDF417: start/stop, codewords, GF(929) ECC
├── decode_maxicode.c           # MaxiCode: fixed 30x33 hex grid, RS, structured data
├── multi_format_reader.c       # Priority-ordered format dispatch
├── alloc_track.c               # Allocation profiling (shared pattern with other benchmarks)
├── stb_image.h                 # Vendored single-header image loader (public domain)
├── Makefile                    # Build with allocator variant detection
├── benchmark.sh                # Head-to-head Java vs C timing comparison
├── JavaZxingDecoder.java       # Java reference for golden output generation
├── test_image_loader_main.c    # Unit test: JPEG/PNG loading, grayscale conversion
├── test_binarizer_main.c       # Unit test: HybridBinarizer threshold correctness
├── test_bit_matrix_main.c      # Unit test: BitMatrix/BitArray get/set/flip/rotate
├── test_reed_solomon_main.c    # Unit test: GF(256) RS encode/decode round-trip
├── test_1d_decode_main.c       # Unit test: decode known 1D barcode images
├── test_2d_decode_main.c       # Unit test: decode known 2D barcode images
├── test_zxing_equivalence.py   # Per-image decode equivalence validation vs Java
├── test_zxing_workload.py      # Operation count and allocation comparison vs Java
└── golden/                     # Reference outputs from Java
```

## Data Flow

```
Image file (JPEG/PNG)
  → image_loader: stb_image decode → grayscale uint8_t[w*h]
  → binarizer: HybridBinarizer adaptive threshold → BitMatrix (1-bit/pixel)
  → multi_format_reader (try in order):
      1. 1D scan: middle-out row scanning → UPC/EAN/Code128/Code39/Code93/Codabar/ITF/RSS
      2. QR Code: 3 finder patterns → alignment → grid sample → RS → data decode
      3. Data Matrix: L-shaped finder → grid sample → RS → data decode
      4. Aztec: bullseye center → orientation → mode msg → RS → data decode
      5. PDF417: start/stop bars → codewords → GF(929) ECC → data decode
      6. MaxiCode: fixed hex grid → RS → data decode
  → DecodeResult { format, text, raw_bytes }
```

## Key Data Structures

```c
typedef enum {
    FORMAT_UPC_A, FORMAT_UPC_E, FORMAT_EAN_13, FORMAT_EAN_8,
    FORMAT_CODE_39, FORMAT_CODE_93, FORMAT_CODE_128,
    FORMAT_CODABAR, FORMAT_ITF, FORMAT_RSS_14, FORMAT_RSS_EXPANDED,
    FORMAT_QR_CODE, FORMAT_DATA_MATRIX, FORMAT_AZTEC,
    FORMAT_PDF_417, FORMAT_MAXICODE,
    FORMAT_UNKNOWN
} BarcodeFormat;

typedef struct {
    uint32_t *bits;        // packed bit storage (32 bits per word)
    int width, height;
} BitMatrix;

typedef struct {
    uint32_t *bits;
    int size;
} BitArray;

typedef struct {
    uint8_t *data;         // grayscale luminance values
    int width, height;
} LuminanceSource;

typedef struct {
    char *text;            // decoded text (heap allocated)
    uint8_t *raw_bytes;    // raw byte data
    int raw_len;
    BarcodeFormat format;
} DecodeResult;
```

## Algorithm Details

### HybridBinarizer

Matches ZXing's `HybridBinarizer`:
1. Divide image into 8x8 pixel blocks
2. For each block: compute average luminance
3. Smooth thresholds with neighboring blocks (3x3 averaging)
4. For each pixel: black if luminance < block threshold, white otherwise
5. Edge blocks inherit nearest valid block's threshold

### Reed-Solomon Error Correction

**GF(256)** implementation shared by QR Code, Data Matrix, and Aztec:
- Generator polynomials: QR uses 0x11D, Data Matrix uses 0x12D, Aztec uses 0x12D
- Syndrome calculation, Berlekamp-Massey or Euclidean algorithm for error locator
- Chien search for error positions, Forney algorithm for error magnitudes

**GF(929)** separate implementation for PDF417:
- Same algorithmic structure but arithmetic in GF(929) using modular ops

### 1D Barcode Detection (detector_1d.c)

ZXing's `OneDReader` approach:
1. Start from image center row, alternate scanning above/below
2. For each candidate row: count black/white run lengths
3. Try each 1D format's characteristic start/guard pattern
4. On pattern match: delegate to format-specific decoder
5. If `try_harder`: scan more rows (every other row vs every 8th)

### QR Code (decode_qr.c)

1. **FinderPatternFinder**: Scan rows for 1:1:3:1:1 ratio patterns, cluster into 3 groups
2. **Alignment pattern**: For version ≥2, locate alignment pattern near expected position
3. **Perspective transform**: Map finder corners → grid coordinates
4. **Grid sampling**: Extract bit values at module centers
5. **Format info**: XOR with mask pattern 0x5412, determine ECC level + mask
6. **Mask removal**: Apply one of 8 mask patterns
7. **Version info**: For version ≥7, read version information blocks
8. **Data blocks**: Interleave data/ECC codewords per version table
9. **RS error correction**: Correct each block
10. **Bitstream decode**: Parse mode indicators (numeric, alphanumeric, byte, kanji, ECI)

### Data Matrix (decode_datamatrix.c)

1. **L-shaped finder**: Detect solid border (bottom + left) and alternating border (top + right)
2. **Size determination**: Count modules along borders
3. **Grid sampling**: Perspective transform to extract modules
4. **ECC200**: Reed-Solomon over GF(256) with polynomial 0x12D
5. **Data decode**: ASCII, C40, Text, X12, EDIFACT, Base256 encodings

### Aztec (decode_aztec.c)

1. **Bullseye detection**: Find concentric rings at center
2. **Orientation**: Identify orientation marks at bullseye edges
3. **Mode message**: Read compact or full mode message (layer count, data words)
4. **Grid sampling**: Read data bits in layers spiraling outward
5. **RS decode**: GF(256) with poly 0x12D (compact) or larger field
6. **Data decode**: Parse encoding modes (upper, lower, mixed, punct, digit, binary)

### PDF417 (decode_pdf417.c)

1. **Start/stop detection**: Find distinctive 17-module start and stop patterns
2. **Codeword extraction**: Each row → 4 symbol characters of 17 modules each
3. **Row indicators**: Left/right indicators give row number and column count
4. **ECC**: Reed-Solomon over GF(929) — separate from GF(256) RS
5. **Data compaction**: Text (alpha/lower/mixed/punct sub-modes), byte, numeric

### MaxiCode (decode_maxicode.c)

1. **Grid**: Fixed 30 columns × 33 rows of hexagonal modules
2. **Bullseye**: Central finder pattern (concentric circles)
3. **Data extraction**: Read modules in specific order
4. **RS decode**: Two separate RS blocks (primary + secondary message)
5. **Data**: Structured Carrier Message (postal) or Standard Symbol

### RSS-14 / RSS Expanded (decode_rss.c)

1. **RSS-14**: Two-part symbol with outside and inside character pairs
2. **RSS Expanded**: Variable-length, composed of stacked sub-symbols
3. **Data**: AI element strings (GS1 encoding)

## Threading Model

Same as other C benchmarks:
- `-t N` flag for thread count
- Shared file list with atomic index (no lock needed for read-only work queue)
- Each thread: pull next file index, load image, decode, write result
- Per-thread output files: `zxing.out<thread_id>`
- Main thread: merge counts, print summary

## CLI Interface

```
Usage: zxing [options]

Preset mode:
  -s <size>            small | default (resolves paths and file sets)

Manual mode:
  --input <dir>        Input directory to scan recursively

Options:
  -n <N>               Iterations (default: 1)
  -t <N>               Threads (default: 1)
  --try-harder         Enable thorough scanning (more row attempts)
  --dump-results       Write decoded text to .txt files alongside images
  --output <dir>       Output directory (default: "scratch")
  --alloc-stats        Print allocation statistics (single-threaded only)
  --workload-stats <path>  Write JSON with counters and allocation data
```

## Output Format

Matches Java DaCapo behavior:
```
\nDecoded N files out of M successfully (P%)\n
```

With `--dump-results`: writes `<image_basename>.txt` containing decoded text for each successfully decoded image.

## Validation

### 1. Golden Reference Generation (JavaZxingDecoder.java)

Uses ZXing library with identical hints:
```java
// Hints: TRY_HARDER=true, POSSIBLE_FORMATS=all 16
// For each image: filepath \t format_name \t decoded_text
// Output: golden/decode_results.tsv + golden/workload_stats.json
```

### 2. Equivalence Tests (test_zxing_equivalence.py)

| Test | Metric | Target |
|------|--------|--------|
| test_decode_count | Same number of images processed | exact |
| test_hit_miss_agreement | Both decode or both fail on same images | ≥90% |
| test_decoded_text_match | Exact text match on images both decode | 100% |
| test_format_agreement | Same barcode format detected | ≥95% |

### 3. Workload Tests (test_zxing_workload.py)

| Test | Metric | Target |
|------|--------|--------|
| test_images_processed | Both process same count | exact |
| test_decode_attempts | Decode attempt counts | within 10% |
| test_allocation_nontrivial_c | C allocations > 100, bytes > 10KB | pass |
| test_allocation_nontrivial_java | Java allocations > 1000, bytes > 100KB | pass |
| test_allocation_both_substantial | Both allocate > 100KB | pass |

### 4. Timing Comparison (benchmark.sh)

```bash
# C version
time ./zxing -s "$SIZE" -n "$ITERS" -t "$THREADS"
# Java DaCapo
time java -Ddacapo.zxing.threads=$THREADS -jar dacapo.jar zxing -s "$SIZE" -n "$ITERS"
```

## Image Loading

**stb_image.h** (vendored, public domain, Sean Barrett):
- Single `#include` with `STB_IMAGE_IMPLEMENTATION` in one .c file
- Loads JPEG, PNG → requested format (grayscale for our use)
- Zero external dependencies
- `stbi_load(path, &w, &h, &channels, 1)` → `uint8_t*` grayscale

## Build System (Makefile)

Follows existing benchmark pattern:
- `make` — build with system malloc
- `make ALLOC=tcmalloc` / `mimalloc` / `jemalloc` — allocator variants
- `make test` — run all 6 C unit test drivers
- `make test-equivalence` — run Python equivalence + workload validation vs Java
- `make clean` — remove artifacts
- Auto-detects available allocators via pkg-config

### Unit Test Targets

| Target | Driver | Tests |
|--------|--------|-------|
| `test_image_loader` | `test_image_loader_main.c` | Load JPEG/PNG, verify dimensions, grayscale pixel values |
| `test_binarizer` | `test_binarizer_main.c` | Adaptive thresholding, block boundaries, all-white/all-black |
| `test_bit_matrix` | `test_bit_matrix_main.c` | Get/set/flip bits, rotate 90/180/270, mirror, row extraction |
| `test_reed_solomon` | `test_reed_solomon_main.c` | GF(256) arithmetic, encode → inject errors → decode round-trip |
| `test_1d_decode` | `test_1d_decode_main.c` | Decode benchmark 1D images (UPC-A, EAN-13, Code128, Code39, ITF) |
| `test_2d_decode` | `test_2d_decode_main.c` | Decode benchmark 2D images (QR, DataMatrix, PDF417) |

## Dependencies

- C compiler (gcc/clang)
- stb_image.h (vendored)
- pthreads (for threading)
- Python 3 + pytest (for validation)
- Java + ZXing JAR (for golden generation only)

## Allocation Profile (Expected)

Based on ZXing's DaCapo stats:
- Average object size: 115 bytes
- Median object size: 32 bytes
- Allocation rate: ~2,097 bytes/μsec
- Per-image: BitMatrix allocation, row buffers, RS polynomial arrays, string building
- Significant alloc/free churn per image decode cycle
