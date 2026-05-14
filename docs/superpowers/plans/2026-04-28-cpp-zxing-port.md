# cpp-zxing Port Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fresh C++17 port of `c-zxing` (parallel to `cpp-biojava/a1`) that closes the ~94 MB byte-allocation gap vs Java DaCapo `zxing` while remaining functionally equivalent on the small benchmark set (≥ 90 % hit/miss agreement, ≥ 90 % text match — same gates as `c-zxing/test_zxing_equivalence.py`).

**Architecture:** Translation port. Each `.c` file in `c-zxing/` becomes a `.cpp` file in `cpp-zxing/` with the same function names and the same algorithms. The only structural difference is that intermediate data structures Java heap-allocates per decode (`BitMatrix` clones on rotation/transposition, `Detector` finder-pattern vectors, `Decoder` codewords arrays, `FormatInformation`/`VersionInformation`, `Result.text` via `StringBuilder`) are heap-allocated via `std::shared_ptr<BitMatrix>` / `std::vector<FinderPatternPtr>` / `std::vector<int>` / `std::string`, instead of being stack-allocated or reused as the C port does. **No virtual dispatch** — that's where `cpp-biojava/a3` paid non-GC overhead. Use plain functions and value/`shared_ptr` types.

**Tech Stack:** C++17, CMake/CTest (mirrors `cpp-biojava/a1/CMakeLists.txt`). Links `cpp_common_alloc_track` (operator-new/delete interposer in `cpp-common/alloc_track.cpp`) and `cpp_common_mallinfo_check` (mallinfo2 cross-check). Image loading via the existing `stb_image.h` (header-only, copied from `c-zxing/`). Pthreads for the worker pool. pytest for equivalence (reuses `c-zxing/golden/decode_results.tsv`).

**Reference data (current state, captured on Linux host `ip-172-31-24-155`, OpenJDK 21.0.10, small size):**
- C (`c-zxing`): **4.63 MB** allocated / **2.59 MB** peak RSS
- Java DaCapo zxing: **99.00 MB** allocated / **99.00 MB** heap
- Ratio: **21.38×** byte-flag, **38.17×** RSS-flag
- Source: `benchmarks/perf_harness/results_alloc_fidelity/zxing_small_fidelity_block.md`

**Acceptance gap target after this plan:** ≤ 2× allocated bytes vs Java (i.e. ≥ ~50 MB allocated by `cpp_zxing` on small), with full small-image equivalence preserved.

**Out of scope:**
- Closing the default-size 44 % vs 76 % decode-rate gap (missing Aztec / MaxiCode decoders — `c-zxing/decode_aztec.c` and `c-zxing/decode_maxicode.c` are stubs). The cpp port translates those stubs verbatim. A separate plan can implement them.
- Modifying `c-zxing/`. The C port stays as-is so the comparison `c-zxing` vs `cpp-zxing` vs Java is well-defined.
- gem5 / oracle-replay integration. Those plug in via the existing `perf_harness/benchmarks.yaml` entry once Phase 5 lands.

---

## File Structure

The new directory `benchmarks/cpp-zxing/` mirrors `cpp-biojava/a1/` layout. One `.cpp` per `.c` source in `c-zxing/`, all sharing one public header `zxing.hpp`. The `pdf417_tables.h` data table and `stb_image.h` header are copied verbatim — they're pure data / a single-header library.

**Files created:**

```
benchmarks/cpp-zxing/
├── CMakeLists.txt                     # Mirrors cpp-biojava/a1/CMakeLists.txt
├── README.md                          # 1 paragraph: what this is, how it relates to c-zxing
├── stb_image.h                        # COPY of c-zxing/stb_image.h verbatim
├── pdf417_tables.h                    # COPY of c-zxing/pdf417_tables.h verbatim
├── zxing.hpp                          # Public header — types, allocators, function decls (replaces zxing.h)
├── alloc_helpers.hpp                  # tracked_* shims that delegate to cpp_common_alloc_track
│
├── bit_matrix.cpp                     # Phase 1 — BitMatrix + BitArray
├── image_loader.cpp                   # Phase 1
├── binarizer.cpp                      # Phase 1
│
├── detector_1d.cpp                    # Phase 2
├── decode_upc_ean.cpp                 # Phase 2
├── decode_code128.cpp                 # Phase 2
├── decode_code39.cpp                  # Phase 2
├── decode_code93.cpp                  # Phase 2
├── decode_codabar.cpp                 # Phase 2
├── decode_itf.cpp                     # Phase 2
├── decode_rss.cpp                     # Phase 2
│
├── decode_qr.cpp                      # Phase 3 — biggest contributor
├── decode_datamatrix.cpp              # Phase 3
├── decode_aztec.cpp                   # Phase 3 (stub, mirrors c-zxing)
├── decode_pdf417.cpp                  # Phase 3
├── decode_maxicode.cpp                # Phase 3 (stub, mirrors c-zxing)
│
├── reed_solomon.cpp                   # Phase 4
│
├── multi_format_reader.cpp            # Phase 5
├── main.cpp                           # Phase 5 — bench::parse_args + worker pool
│
├── test_bit_matrix_main.cpp           # Phase 1 unit test
├── test_binarizer_main.cpp            # Phase 1 unit test
├── test_image_loader_main.cpp         # Phase 1 unit test
├── test_reed_solomon_main.cpp         # Phase 4 unit test
├── test_1d_decode_main.cpp            # Phase 2 integration test
├── test_2d_decode_main.cpp            # Phase 3 integration test
├── test_cpp_zxing_equivalence.py      # Phase 5 — reuses c-zxing/golden/decode_results.tsv
└── scratch/                           # gitignored; created at first run
```

**Files modified:**

- `benchmarks/CMakeLists.txt` — add `cpp-zxing` to the `foreach(_bench …)` list (currently lines 45-47).
- `benchmarks/perf_harness/benchmarks.yaml` — add a `zxing-cpp` entry mirroring the existing `lusearch-cpp` / `biojava-cpp-a1` entries.

**Files deleted:** none.

---

## Operating principles (read first)

1. **Translate; don't redesign.** Each function in a `c-zxing` `.c` file maps to a same-named function in the corresponding `cpp-zxing` `.cpp` file. Same algorithm, same control flow. The only changes:
   - `(BitMatrix *) TRACKED_MALLOC(...)` → `std::make_shared<BitMatrix>(...)`
   - `(int *) malloc(n * sizeof(int))` → `std::vector<int>(n)`
   - `char *` accumulation buffers → `std::string` with `+=`
   - In-place `bm_rotate90` (which steals the `bits` array) → return a fresh `std::shared_ptr<BitMatrix>`
2. **No virtual dispatch.** No abstract base classes for `Reader` / `Binarizer` etc. Use plain free functions and `enum`-tagged structs (same as `c-zxing`). `cpp-biojava/a3` showed vtables add measurable overhead.
3. **Allocation tracking comes from `cpp_common_alloc_track`.** That library overrides global `operator new` / `operator delete`, so all `std::make_shared`, `std::vector` growth, and `std::string` allocations are counted automatically. There is no per-call `TRACKED_MALLOC` macro in C++.
4. **Equivalence over performance.** Every phase ends with the equivalence gate green. If a translation breaks decoding, fix the translation — don't relax the gate.
5. **TDD, frequent commits.** Each task ends with a `git commit`. The plan has ~50 tasks; expect ~50 commits.

---

## Phase 1: Bootstrap — directory, CMake target, BitMatrix/BitArray, image_loader

**Why first:** Phases 2–5 need a buildable target, allocation tracking, a known-good `BitMatrix`, and image loading. Phase 1 stands up infrastructure and proves end-to-end build + test wiring.

### Task 1.1: Create directory + add to top-level CMake

**Files:**
- Create: `benchmarks/cpp-zxing/CMakeLists.txt` (initial — empty target list, just sets warnings)
- Create: `benchmarks/cpp-zxing/README.md`
- Modify: `benchmarks/CMakeLists.txt:45-47` — add `cpp-zxing` to the `foreach(_bench …)` list

- [ ] **Step 1: Create the directory and stub CMakeLists**

```bash
mkdir -p /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing/scratch
```

- [ ] **Step 2: Write `cpp-zxing/CMakeLists.txt` with shared warnings + empty target list**

```cmake
# cpp-zxing — fresh C++17 port of c-zxing.
# Mirrors cpp-biojava/a1 layout: one CMakeLists, one main, allocator variants,
# unit + integration tests labeled "unit".

set(CPP_ZXING_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Source list grows phase by phase. Phase 1 adds bit_matrix/binarizer/image_loader.
set(CPP_ZXING_SRCS)

function(zxing_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check Threads::Threads m)
  target_include_directories(${TARGET} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(${TARGET} PRIVATE ${CPP_ZXING_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

# Targets are added incrementally by phase (see plan). Phase 1 will append:
#   add_library(cpp_zxing_core STATIC ${CPP_ZXING_SRCS}) — once SRCS is populated
#   add_executable(cpp_zxing_test_bit_matrix ...)        — and friends
```

- [ ] **Step 3: Write `cpp-zxing/README.md`**

```markdown
# cpp-zxing

Fresh C++17 port of `c-zxing/`, parallel to `cpp-biojava/a1`. Goal: close the
~94 MB byte-allocation gap vs Java DaCapo `zxing` (small size) by allocating
intermediate data structures (BitMatrix clones, finder-pattern vectors,
codewords arrays, format/version info) on the heap the way Java does.

Algorithms are translated verbatim from `c-zxing/`. The only differences are:
heap-allocated intermediates (via `std::shared_ptr` / `std::vector` /
`std::string`) and C++ idioms in place of `TRACKED_MALLOC` macros.

Build: `cmake --build build --target cpp_zxing`. Run: `./cpp_zxing -s small`.
```

- [ ] **Step 4: Edit top-level `benchmarks/CMakeLists.txt` — add `cpp-zxing` to the bench list**

In `benchmarks/CMakeLists.txt`, find the line:

```cmake
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava
               cpp-lusearch cpp-luindex cpp-sunflow)
```

Change to:

```cmake
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava
               cpp-lusearch cpp-luindex cpp-sunflow cpp-zxing)
```

- [ ] **Step 5: Verify CMake configures cleanly**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build 2>&1 | tail -15
```

Expected: `Configuring done`, `Generating done`. No `cpp-zxing` target builds yet — that's correct (no executables defined).

- [ ] **Step 6: Commit**

```bash
git add cpp-zxing/CMakeLists.txt cpp-zxing/README.md CMakeLists.txt
git commit -m "feat(cpp-zxing): Phase 1 Task 1 — bootstrap directory + CMake target"
```

### Task 1.2: Copy stb_image.h and pdf417_tables.h verbatim

**Files:**
- Create: `cpp-zxing/stb_image.h` (copy of `c-zxing/stb_image.h`)
- Create: `cpp-zxing/pdf417_tables.h` (copy of `c-zxing/pdf417_tables.h`)

- [ ] **Step 1: Copy both files**

```bash
cp /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-zxing/stb_image.h \
   /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing/stb_image.h
cp /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-zxing/pdf417_tables.h \
   /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing/pdf417_tables.h
```

- [ ] **Step 2: Confirm byte-for-byte identical**

```bash
diff /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-zxing/stb_image.h \
     /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing/stb_image.h
diff /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-zxing/pdf417_tables.h \
     /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing/pdf417_tables.h
```

Expected: no output from either diff.

- [ ] **Step 3: Commit**

```bash
git add cpp-zxing/stb_image.h cpp-zxing/pdf417_tables.h
git commit -m "feat(cpp-zxing): Phase 1 Task 2 — copy stb_image + pdf417_tables verbatim"
```

### Task 1.3: Write zxing.hpp public header (types + free function decls)

**Files:**
- Create: `cpp-zxing/zxing.hpp`

The header mirrors `c-zxing/zxing.h` but uses C++ idioms: `enum class` for formats, `struct` types are kept simple (no virtual destructors), `std::shared_ptr<BitMatrix>` for return types from `bm_clone` / `bm_rotate90`, `std::vector` for variable-length arrays, `std::string` for `DecodeResult::text`. The static helper `format_name` becomes a `const char*` returning function. **No `TRACKED_MALLOC` macros** — `cpp_common_alloc_track` interposes global `operator new` / `operator delete`.

- [ ] **Step 1: Write the header**

```cpp
#ifndef CPP_ZXING_HPP
#define CPP_ZXING_HPP

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace zxing {

enum class BarcodeFormat : int {
    UPC_A, UPC_E, EAN_13, EAN_8,
    CODE_39, CODE_93, CODE_128,
    CODABAR, ITF,
    RSS_14, RSS_EXPANDED,
    QR_CODE, DATA_MATRIX, AZTEC,
    PDF_417, MAXICODE,
    UNKNOWN
};
constexpr int kFormatCount = static_cast<int>(BarcodeFormat::UNKNOWN);

const char* format_name(BarcodeFormat f);

// ── Core data structures ────────────────────────────────────────────
struct BitMatrix {
    std::vector<uint32_t> bits;   // packed 32 bits per word
    int width = 0;
    int height = 0;
    int row_size = 0;             // (width+31)/32

    BitMatrix(int w, int h);
    bool get(int x, int y) const;
    void set(int x, int y);
    void unset(int x, int y);
    void flip_xy(int x, int y);
    void flip_all();
    void clear();
    void set_region(int left, int top, int w, int h);
};

struct BitArray {
    std::vector<uint32_t> bits;
    int size = 0;

    BitArray() = default;
    explicit BitArray(int n);
    bool get(int i) const;
    void set(int i);
    void flip(int i);
    int  next_set(int from) const;
    int  next_unset(int from) const;
    void clear();
    void reverse();
    void append_bit(bool bit);
    void append_bits(int value, int num_bits);
};

// Row read helpers (allocate-into-existing-row).
void bm_get_row(const BitMatrix& m, int y, BitArray& row);
void bm_set_row(BitMatrix& m, int y, const BitArray& row);

// Returns a fresh heap matrix — Java-style allocation. Caller holds the shared_ptr.
std::shared_ptr<BitMatrix> bm_rotate90(const BitMatrix& m);
std::shared_ptr<BitMatrix> bm_rotate180(const BitMatrix& m);
std::shared_ptr<BitMatrix> bm_mirror(const BitMatrix& m);
std::shared_ptr<BitMatrix> bm_clone(const BitMatrix& m);

struct LuminanceSource {
    std::vector<uint8_t> data;   // grayscale luminance
    int width = 0;
    int height = 0;
};

struct ResultPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct DecodeResult {
    std::string text;
    std::vector<uint8_t> raw_bytes;
    BarcodeFormat format = BarcodeFormat::UNKNOWN;
    std::vector<ResultPoint> result_points;
};

struct DecodeHints {
    bool try_harder = false;
    bool formats[kFormatCount] = {};
};

// ── Image loader ────────────────────────────────────────────────────
std::shared_ptr<LuminanceSource> image_load(const char* path);

// ── Binarizer ────────────────────────────────────────────────────────
std::shared_ptr<BitMatrix> hybrid_binarize(const LuminanceSource& src);
std::shared_ptr<BitMatrix> global_histogram_binarize(const LuminanceSource& src);
bool global_histogram_row(const LuminanceSource& src, int y, BitArray& row);

// ── Reed-Solomon (Phase 4) — declarations only here ─────────────────
struct GaloisField;
GaloisField* gf_qr_code();
GaloisField* gf_data_matrix();
GaloisField* gf_aztec_data_6();
GaloisField* gf_aztec_data_8();
GaloisField* gf_aztec_data_10();
GaloisField* gf_aztec_data_12();
GaloisField* gf_aztec_param();
GaloisField* gf_maxicode();
int gf_exp(const GaloisField* gf, int a);
int gf_log(const GaloisField* gf, int a);
int gf_multiply(const GaloisField* gf, int a, int b);
int gf_inverse(const GaloisField* gf, int a);
int rs_decode(const GaloisField* gf, std::vector<int>& received, int num_ec);
int rs_decode_pdf417(std::vector<int>& received, int num_ec);

// ── 1D detection (Phase 2) ───────────────────────────────────────────
bool record_pattern(const BitArray& row, int start, std::vector<int>& counters);
void record_pattern_reverse(const BitArray& row, int start, std::vector<int>& counters);
float pattern_match_variance(const std::vector<int>& counters,
                             const int* pattern, int len, float max_individual);

std::shared_ptr<DecodeResult> detect_1d(const BitMatrix& matrix, const DecodeHints& hints);
std::shared_ptr<DecodeResult> detect_1d_global_histogram(const LuminanceSource& src,
                                                          const DecodeHints& hints);

// ── 1D decoders (Phase 2) ────────────────────────────────────────────
std::shared_ptr<DecodeResult> decode_ean13_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_ean8_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_upca_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_upce_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_code128_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_code39_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_code93_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_codabar_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_itf_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_rss14_row(int row_number, const BitArray& row);
std::shared_ptr<DecodeResult> decode_rss_expanded_row(int row_number, const BitArray& row);

// ── 2D decoders (Phase 3) ────────────────────────────────────────────
std::shared_ptr<DecodeResult> decode_qr(const BitMatrix& matrix, const DecodeHints& hints);
std::shared_ptr<DecodeResult> decode_datamatrix(const BitMatrix& matrix, const DecodeHints& hints);
std::shared_ptr<DecodeResult> decode_aztec(const BitMatrix& matrix, const DecodeHints& hints);
std::shared_ptr<DecodeResult> decode_pdf417(const BitMatrix& matrix, const DecodeHints& hints);
std::shared_ptr<DecodeResult> decode_maxicode(const BitMatrix& matrix, const DecodeHints& hints);

// ── Multi-format reader (Phase 5) ────────────────────────────────────
std::shared_ptr<DecodeResult> multi_format_decode(const LuminanceSource& src,
                                                   const DecodeHints& hints);

// ── Workload counters (incremented from main.cpp / multi_format_reader.cpp) ─
extern std::atomic<long> wl_images_processed;
extern std::atomic<long> wl_decode_attempts;
extern std::atomic<long> wl_decode_successes;

}  // namespace zxing

#endif  // CPP_ZXING_HPP
```

- [ ] **Step 2: Verify it parses (compile check via a one-liner translation unit)**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing
echo '#include "zxing.hpp"
int main(){return 0;}' > /tmp/zxing_hpp_compile_check.cpp
clang++ -std=c++17 -I. -fsyntax-only /tmp/zxing_hpp_compile_check.cpp
```

Expected: no output (clean parse). If it errors, fix the header before continuing.

- [ ] **Step 3: Commit**

```bash
git add cpp-zxing/zxing.hpp
git commit -m "feat(cpp-zxing): Phase 1 Task 3 — public header (types + decls)"
```

### Task 1.4: Implement BitMatrix + BitArray (TDD)

**Files:**
- Create: `cpp-zxing/bit_matrix.cpp`
- Create: `cpp-zxing/test_bit_matrix_main.cpp`

**Why TDD here:** `BitMatrix` is touched by every subsequent phase. A wrong bit-packing function silently corrupts every decoder. Tests pin behavior before any decoder depends on it.

The translation rules from `c-zxing/bit_matrix.c`:

| C version | C++ version |
|---|---|
| `BitMatrix *m = TRACKED_MALLOC(...); m->bits = TRACKED_CALLOC(...)` | constructor: `bits.assign(row_size * height, 0)` |
| `bm_set/get/unset/flip_xy` | member function — same body, swap `m->` for nothing |
| `bm_clone(m)` returns owned `BitMatrix*` | returns `std::shared_ptr<BitMatrix>` via `std::make_shared` |
| `bm_rotate90` mutates in-place via `tmp` swap | returns a fresh `std::shared_ptr<BitMatrix>` (does NOT mutate input) |
| `ba_create(n)` | constructor: `bits.assign((n+31)/32 or 1, 0); size = n` |
| `ba_ensure_capacity` (realloc growth) | `bits.resize(words_needed)` (vector grows via reallocation, counted by `cpp_common_alloc_track`) |

- [ ] **Step 1: Write the failing test for BitMatrix basics**

`cpp-zxing/test_bit_matrix_main.cpp`:

```cpp
#include "zxing.hpp"
#include <cassert>
#include <cstdio>

using namespace zxing;

static void test_construct_zero_init() {
    BitMatrix m(40, 30);
    for (int y = 0; y < 30; y++)
        for (int x = 0; x < 40; x++)
            assert(!m.get(x, y));
}

static void test_set_get_unset_flip() {
    BitMatrix m(40, 30);
    m.set(5, 7);
    assert(m.get(5, 7));
    assert(!m.get(6, 7));
    m.unset(5, 7);
    assert(!m.get(5, 7));
    m.flip_xy(10, 20);
    assert(m.get(10, 20));
    m.flip_xy(10, 20);
    assert(!m.get(10, 20));
}

static void test_clone_independence() {
    BitMatrix a(64, 64);
    a.set(1, 2);
    auto b = bm_clone(a);
    assert(b->get(1, 2));
    a.unset(1, 2);
    assert(b->get(1, 2));     // clone unaffected
}

static void test_rotate90_returns_fresh() {
    BitMatrix m(4, 3);
    m.set(0, 0); m.set(1, 0); m.set(0, 2);
    auto r = bm_rotate90(m);
    assert(r->width == 3 && r->height == 4);
    // (x,y) -> (h-1-y, x)
    assert(r->get(2, 0));   // was (0,0)
    assert(r->get(2, 1));   // was (1,0)
    assert(r->get(0, 0));   // was (0,2)
    // input unchanged
    assert(m.get(0, 0));
}

static void test_set_region() {
    BitMatrix m(40, 40);
    m.set_region(2, 3, 4, 5);
    for (int y = 3; y < 8; y++)
        for (int x = 2; x < 6; x++)
            assert(m.get(x, y));
    assert(!m.get(1, 3));
    assert(!m.get(2, 8));
}

static void test_bitarray_basics() {
    BitArray a(100);
    assert(a.size == 100);
    a.set(50);
    assert(a.get(50));
    assert(!a.get(49));
    a.flip(50);
    assert(!a.get(50));

    BitArray b;
    b.append_bit(true); b.append_bit(false); b.append_bit(true);
    assert(b.size == 3);
    assert(b.get(0)); assert(!b.get(1)); assert(b.get(2));

    BitArray c;
    c.append_bits(0b10110, 5);
    assert(c.size == 5);
    assert(c.get(0)); assert(!c.get(1));
    assert(c.get(2)); assert(c.get(3)); assert(!c.get(4));
}

static void test_bitarray_next_set_unset() {
    BitArray a(100);
    a.set(7); a.set(40);
    assert(a.next_set(0) == 7);
    assert(a.next_set(8) == 40);
    assert(a.next_set(41) == 100);
    assert(a.next_unset(7) == 8);
    assert(a.next_unset(40) == 41);
}

int main() {
    test_construct_zero_init();
    test_set_get_unset_flip();
    test_clone_independence();
    test_rotate90_returns_fresh();
    test_set_region();
    test_bitarray_basics();
    test_bitarray_next_set_unset();
    std::puts("test_bit_matrix_main: PASS");
    return 0;
}
```

- [ ] **Step 2: Add the test target to `cpp-zxing/CMakeLists.txt`** (and register it)

Append to `cpp-zxing/CMakeLists.txt`:

```cmake
list(APPEND CPP_ZXING_SRCS bit_matrix.cpp)

add_executable(cpp_zxing_test_bit_matrix test_bit_matrix_main.cpp bit_matrix.cpp)
zxing_configure(cpp_zxing_test_bit_matrix -O0)
add_test(NAME cpp_zxing_bit_matrix COMMAND cpp_zxing_test_bit_matrix
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_zxing_bit_matrix PROPERTIES LABELS "unit")
```

- [ ] **Step 3: Verify the test fails to BUILD (no `bit_matrix.cpp` yet)**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build 2>&1 | tail -5
cmake --build build --target cpp_zxing_test_bit_matrix 2>&1 | tail -10
```

Expected: build error referencing missing `bit_matrix.cpp`. That's the failing test.

- [ ] **Step 4: Write `cpp-zxing/bit_matrix.cpp` — translate from `c-zxing/bit_matrix.c`**

```cpp
#include "zxing.hpp"
#include <cstring>
#include <utility>

namespace zxing {

BitMatrix::BitMatrix(int w, int h)
    : bits(static_cast<size_t>(((w + 31) / 32)) * static_cast<size_t>(h), 0u),
      width(w), height(h), row_size((w + 31) / 32) {}

bool BitMatrix::get(int x, int y) const {
    return (bits[static_cast<size_t>(y) * row_size + (x >> 5)] >> (x & 0x1F)) & 1u;
}
void BitMatrix::set(int x, int y) {
    bits[static_cast<size_t>(y) * row_size + (x >> 5)] |= 1u << (x & 0x1F);
}
void BitMatrix::unset(int x, int y) {
    bits[static_cast<size_t>(y) * row_size + (x >> 5)] &= ~(1u << (x & 0x1F));
}
void BitMatrix::flip_xy(int x, int y) {
    bits[static_cast<size_t>(y) * row_size + (x >> 5)] ^= 1u << (x & 0x1F);
}
void BitMatrix::flip_all() {
    for (auto& w : bits) w = ~w;
}
void BitMatrix::clear() {
    std::fill(bits.begin(), bits.end(), 0u);
}
void BitMatrix::set_region(int left, int top, int w, int h) {
    for (int y = top; y < top + h; y++)
        for (int x = left; x < left + w; x++)
            set(x, y);
}

void bm_get_row(const BitMatrix& m, int y, BitArray& row) {
    if (row.size < m.width) {
        int words_needed = (m.width + 31) / 32;
        if (static_cast<int>(row.bits.size()) < words_needed)
            row.bits.resize(words_needed, 0u);
        row.size = m.width;
    }
    std::memcpy(row.bits.data(),
                m.bits.data() + static_cast<size_t>(y) * m.row_size,
                static_cast<size_t>(m.row_size) * sizeof(uint32_t));
}
void bm_set_row(BitMatrix& m, int y, const BitArray& row) {
    std::memcpy(m.bits.data() + static_cast<size_t>(y) * m.row_size,
                row.bits.data(),
                static_cast<size_t>(m.row_size) * sizeof(uint32_t));
}

std::shared_ptr<BitMatrix> bm_clone(const BitMatrix& m) {
    auto c = std::make_shared<BitMatrix>(m.width, m.height);
    c->bits = m.bits;  // vector copy — counted by alloc_track
    return c;
}
std::shared_ptr<BitMatrix> bm_rotate90(const BitMatrix& m) {
    auto r = std::make_shared<BitMatrix>(m.height, m.width);
    for (int y = 0; y < m.height; y++)
        for (int x = 0; x < m.width; x++)
            if (m.get(x, y))
                r->set(m.height - 1 - y, x);
    return r;
}
std::shared_ptr<BitMatrix> bm_rotate180(const BitMatrix& m) {
    auto r = std::make_shared<BitMatrix>(m.width, m.height);
    for (int y = 0; y < m.height; y++)
        for (int x = 0; x < m.width; x++)
            if (m.get(x, y))
                r->set(m.width - 1 - x, m.height - 1 - y);
    return r;
}
std::shared_ptr<BitMatrix> bm_mirror(const BitMatrix& m) {
    auto r = std::make_shared<BitMatrix>(m.height, m.width);
    for (int y = 0; y < m.height; y++)
        for (int x = 0; x < m.width; x++)
            if (m.get(x, y))
                r->set(y, x);
    return r;
}

// ── BitArray ────────────────────────────────────────────────────────
BitArray::BitArray(int n)
    : bits(static_cast<size_t>((n + 31) / 32 == 0 ? 1 : (n + 31) / 32), 0u),
      size(n) {}

bool BitArray::get(int i) const { return (bits[i >> 5] >> (i & 0x1F)) & 1u; }
void BitArray::set(int i)       { bits[i >> 5] |= 1u << (i & 0x1F); }
void BitArray::flip(int i)      { bits[i >> 5] ^= 1u << (i & 0x1F); }

int BitArray::next_set(int from) const {
    if (from >= size) return size;
    int word_idx = from >> 5;
    uint32_t word = bits[word_idx] & (~0u << (from & 0x1F));
    int total_words = (size + 31) / 32;
    while (word == 0) {
        word_idx++;
        if (word_idx >= total_words) return size;
        word = bits[word_idx];
    }
    int bit = (word_idx << 5) + __builtin_ctz(word);
    return bit < size ? bit : size;
}
int BitArray::next_unset(int from) const {
    if (from >= size) return size;
    int word_idx = from >> 5;
    uint32_t word = ~bits[word_idx] & (~0u << (from & 0x1F));
    int total_words = (size + 31) / 32;
    while (word == 0) {
        word_idx++;
        if (word_idx >= total_words) return size;
        word = ~bits[word_idx];
    }
    int bit = (word_idx << 5) + __builtin_ctz(word);
    return bit < size ? bit : size;
}
void BitArray::clear() { std::fill(bits.begin(), bits.end(), 0u); }

void BitArray::reverse() {
    int n = size;
    for (int i = 0; i < n / 2; i++) {
        bool a = get(i), b = get(n - 1 - i);
        if (b) set(i); else bits[i >> 5] &= ~(1u << (i & 0x1F));
        if (a) set(n - 1 - i); else bits[(n - 1 - i) >> 5] &= ~(1u << ((n - 1 - i) & 0x1F));
    }
}
void BitArray::append_bit(bool bit) {
    int words_needed = (size + 1 + 31) / 32;
    if (static_cast<int>(bits.size()) < words_needed)
        bits.resize(words_needed, 0u);
    if (bit) bits[size >> 5] |= 1u << (size & 0x1F);
    size++;
}
void BitArray::append_bits(int value, int num_bits) {
    int words_needed = (size + num_bits + 31) / 32;
    if (static_cast<int>(bits.size()) < words_needed)
        bits.resize(words_needed, 0u);
    for (int i = num_bits - 1; i >= 0; i--) {
        if ((value >> i) & 1) bits[size >> 5] |= 1u << (size & 0x1F);
        size++;
    }
}

const char* format_name(BarcodeFormat f) {
    static const char* names[] = {
        "UPC_A","UPC_E","EAN_13","EAN_8",
        "CODE_39","CODE_93","CODE_128",
        "CODABAR","ITF","RSS_14","RSS_EXPANDED",
        "QR_CODE","DATA_MATRIX","AZTEC",
        "PDF_417","MAXICODE","UNKNOWN"
    };
    int i = static_cast<int>(f);
    return names[(i < 0 || i > kFormatCount) ? kFormatCount : i];
}

}  // namespace zxing
```

- [ ] **Step 5: Build and run the test**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake --build build --target cpp_zxing_test_bit_matrix 2>&1 | tail -10
ctest --test-dir build -R cpp_zxing_bit_matrix --output-on-failure
```

Expected: build clean (only `-Wpedantic` warnings, if any, are acceptable; warnings-as-errors is NOT enabled), test prints `PASS`, exit 0.

- [ ] **Step 6: Commit**

```bash
git add cpp-zxing/bit_matrix.cpp cpp-zxing/test_bit_matrix_main.cpp cpp-zxing/CMakeLists.txt
git commit -m "feat(cpp-zxing): Phase 1 Task 4 — BitMatrix + BitArray with shared_ptr clones"
```

### Task 1.5: Implement image_loader (TDD)

**Files:**
- Create: `cpp-zxing/image_loader.cpp`
- Create: `cpp-zxing/test_image_loader_main.cpp`

The C version uses a double-copy: `stbi_load` → `TRACKED_MALLOC` → `memcpy` → `stbi_image_free`. The C++ version copies `stbi_load`'s buffer into the `LuminanceSource::data` `std::vector<uint8_t>`, which is allocated via global `operator new` (counted) and freed when the `shared_ptr` drops.

- [ ] **Step 1: Write the failing test**

`cpp-zxing/test_image_loader_main.cpp`:

```cpp
#include "zxing.hpp"
#include <cassert>
#include <cstdio>

using namespace zxing;

int main(int argc, char** argv) {
    const char* path = (argc > 1) ? argv[1]
        : "../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/qrcode-1.png";
    auto src = image_load(path);
    if (!src) {
        std::printf("test_image_loader_main: SKIP (image not found: %s)\n", path);
        return 0;
    }
    assert(src->width > 0);
    assert(src->height > 0);
    assert(static_cast<int>(src->data.size()) == src->width * src->height);
    std::puts("test_image_loader_main: PASS");
    return 0;
}
```

- [ ] **Step 2: Append target wiring to `cpp-zxing/CMakeLists.txt`**

```cmake
list(APPEND CPP_ZXING_SRCS image_loader.cpp)

add_executable(cpp_zxing_test_image_loader test_image_loader_main.cpp image_loader.cpp)
zxing_configure(cpp_zxing_test_image_loader -O0)
add_test(NAME cpp_zxing_image_loader COMMAND cpp_zxing_test_image_loader
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_zxing_image_loader PROPERTIES LABELS "unit")
```

- [ ] **Step 3: Run; expect link failure (no `image_load` symbol yet)**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake --build build --target cpp_zxing_test_image_loader 2>&1 | tail -10
```

Expected: linker error — `undefined reference to zxing::image_load`.

- [ ] **Step 4: Write `cpp-zxing/image_loader.cpp`**

```cpp
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "zxing.hpp"

namespace zxing {

std::shared_ptr<LuminanceSource> image_load(const char* path) {
    int w, h, channels;
    uint8_t* raw = stbi_load(path, &w, &h, &channels, 1);  // grayscale
    if (!raw) return nullptr;

    auto src = std::make_shared<LuminanceSource>();
    src->width = w;
    src->height = h;
    src->data.assign(raw, raw + static_cast<size_t>(w) * h);
    stbi_image_free(raw);
    return src;
}

}  // namespace zxing
```

- [ ] **Step 5: Build and run**

```bash
cmake --build build --target cpp_zxing_test_image_loader 2>&1 | tail -10
ctest --test-dir build -R cpp_zxing_image_loader --output-on-failure
```

Expected: PASS (or SKIP if benchmark dataset is absent — in which case re-run from a host where it's present).

- [ ] **Step 6: Commit**

```bash
git add cpp-zxing/image_loader.cpp cpp-zxing/test_image_loader_main.cpp cpp-zxing/CMakeLists.txt
git commit -m "feat(cpp-zxing): Phase 1 Task 5 — image_loader (stb_image -> shared_ptr<LuminanceSource>)"
```

### Task 1.6: Implement binarizer (TDD with golden image check)

**Files:**
- Create: `cpp-zxing/binarizer.cpp`
- Create: `cpp-zxing/test_binarizer_main.cpp`

Translate `c-zxing/binarizer.c` 1:1, replacing `(BitMatrix *)bm_create(w, h)` with `std::make_shared<BitMatrix>(w, h)` and `bm_set(m, x, y)` with `m->set(x, y)`. Keep the same module-block algorithm, the same `BLOCK_SIZE = 8`, and the same per-block black-point logic. The function returns `std::shared_ptr<BitMatrix>`.

- [ ] **Step 1: Write the failing test**

`cpp-zxing/test_binarizer_main.cpp`:

```cpp
#include "zxing.hpp"
#include <cassert>
#include <cstdio>

using namespace zxing;

int main() {
    const char* path = "../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/qrcode-1.png";
    auto src = image_load(path);
    if (!src) { std::puts("test_binarizer_main: SKIP (image not found)"); return 0; }

    auto matrix = hybrid_binarize(*src);
    assert(matrix);
    assert(matrix->width == src->width);
    assert(matrix->height == src->height);

    // Smoke check: at least some bits set (the QR code has black squares),
    // and at least some bits clear (the background).
    int set_count = 0, total = 0;
    for (int y = 0; y < matrix->height; y++) {
        for (int x = 0; x < matrix->width; x++) {
            total++;
            if (matrix->get(x, y)) set_count++;
        }
    }
    assert(set_count > 0);
    assert(set_count < total);

    auto matrix2 = global_histogram_binarize(*src);
    assert(matrix2);

    BitArray row;
    bool ok = global_histogram_row(*src, src->height / 2, row);
    assert(ok);
    assert(row.size == src->width);

    std::puts("test_binarizer_main: PASS");
    return 0;
}
```

- [ ] **Step 2: Wire into `cpp-zxing/CMakeLists.txt`**

```cmake
list(APPEND CPP_ZXING_SRCS binarizer.cpp)

add_executable(cpp_zxing_test_binarizer test_binarizer_main.cpp
               binarizer.cpp bit_matrix.cpp image_loader.cpp)
zxing_configure(cpp_zxing_test_binarizer -O0)
add_test(NAME cpp_zxing_binarizer COMMAND cpp_zxing_test_binarizer
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_zxing_binarizer PROPERTIES LABELS "unit")
```

- [ ] **Step 3: Translate `c-zxing/binarizer.c` → `cpp-zxing/binarizer.cpp`**

Apply the rules above. Keep all helper functions `static` (file-local). Public entry points `hybrid_binarize`, `global_histogram_binarize`, `global_histogram_row` go in `namespace zxing`. The `LuminanceSource*` parameter becomes `const LuminanceSource&`.

The full translation is mechanical — same control flow, same constants, same block logic. The two algorithm-bearing helpers (`calculate_black_points`, `calculate_threshold_for_block`) translate verbatim except for `(uint8_t *)` → `const std::vector<uint8_t>&` parameter and `[i]` indexing stays the same.

- [ ] **Step 4: Build and run**

```bash
cmake --build build --target cpp_zxing_test_binarizer 2>&1 | tail -10
ctest --test-dir build -R cpp_zxing_binarizer --output-on-failure
```

Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add cpp-zxing/binarizer.cpp cpp-zxing/test_binarizer_main.cpp cpp-zxing/CMakeLists.txt
git commit -m "feat(cpp-zxing): Phase 1 Task 6 — hybrid + global histogram binarizer"
```

### Task 1.7: Phase 1 exit gate — full ctest green for `unit` label

- [ ] **Step 1: Run all `unit`-labelled cpp-zxing tests**

```bash
ctest --test-dir build -L unit -R cpp_zxing_ --output-on-failure
```

Expected: all three tests pass — `cpp_zxing_bit_matrix`, `cpp_zxing_image_loader`, `cpp_zxing_binarizer`. If `image_loader` or `binarizer` SKIP because the dataset is absent, that's acceptable for this gate; rerun on a host with the dataset before merging.

- [ ] **Step 2: No commit** (the gate is a check, not a code change). If it fails, return to the failing task.

---

## Phase 2: 1D barcode decoders + detector_1d

**Why before 2D:** The Phase 5 multi-format reader exercises the 1D path first (it's cheaper); landing 1D first lets us run the equivalence harness against the small dataset's UPC/EAN/Code128 images and confirm the pipeline plumbing before tackling QR.

The translation rules add to those from Phase 1:

| C version | C++ version |
|---|---|
| `int counters[N]; record_pattern(row, start, counters, N)` | `std::vector<int> counters(N); record_pattern(row, start, counters)` (length implicit in `counters.size()`) |
| `result_create(FORMAT_X, "text")` | `auto r = std::make_shared<DecodeResult>(); r->format = BarcodeFormat::X; r->text = "text"; return r;` |
| `result_create_bytes(FMT, str, bytes, len)` | similar but `r->raw_bytes.assign(bytes, bytes+len)` |
| `char buf[N]; … snprintf(buf,…)` | `std::string text; text += …` (allocates) |
| `int *codewords = malloc(n * sizeof(int))` | `std::vector<int> codewords(n)` |

Each 1D decoder is one task. They're independent; if the user picks subagent-driven execution, dispatch them in parallel.

### Task 2.1: detector_1d.cpp

**Files:**
- Create: `cpp-zxing/detector_1d.cpp`
- Modify: `cpp-zxing/CMakeLists.txt` — append `detector_1d.cpp` to `CPP_ZXING_SRCS`.

- [ ] **Step 1: Translate `c-zxing/detector_1d.c` line-by-line**

Same algorithm. Public entries `detect_1d`, `detect_1d_global_histogram`, `record_pattern`, `record_pattern_reverse`, `pattern_match_variance` go in `namespace zxing`. The `BitArray*` parameters become `const BitArray&`. The `int counters[]` style with explicit length becomes `std::vector<int>&`. `BitArray row` should be a local `BitArray`, not `BitArray *`.

- [ ] **Step 2: Build (no test for detector_1d alone — its sibling `decode_*_row` functions are tested in Tasks 2.2–2.9)**

```bash
cmake --build build --target cpp_zxing_test_binarizer 2>&1 | tail -5
```

(Re-using the existing target verifies the `cpp-zxing` tree compiles with the new `.cpp`.)

- [ ] **Step 3: Commit**

```bash
git add cpp-zxing/detector_1d.cpp cpp-zxing/CMakeLists.txt
git commit -m "feat(cpp-zxing): Phase 2 Task 1 — detector_1d translation"
```

### Tasks 2.2–2.9: Per-format 1D decoders

For each of the eight files below, the task is identical in shape — only the file changes. Each task has the same four steps (translate, append source to `CPP_ZXING_SRCS`, build, commit). Do not skip the per-file commit; it makes bisecting failures trivial.

**Files (one task per file):**

| Task | C source                       | C++ destination                  |
|------|--------------------------------|----------------------------------|
| 2.2  | `c-zxing/decode_upc_ean.c`     | `cpp-zxing/decode_upc_ean.cpp`   |
| 2.3  | `c-zxing/decode_code128.c`     | `cpp-zxing/decode_code128.cpp`   |
| 2.4  | `c-zxing/decode_code39.c`      | `cpp-zxing/decode_code39.cpp`    |
| 2.5  | `c-zxing/decode_code93.c`      | `cpp-zxing/decode_code93.cpp`    |
| 2.6  | `c-zxing/decode_codabar.c`     | `cpp-zxing/decode_codabar.cpp`   |
| 2.7  | `c-zxing/decode_itf.c`         | `cpp-zxing/decode_itf.cpp`       |
| 2.8  | `c-zxing/decode_rss.c`         | `cpp-zxing/decode_rss.cpp`       |

For each task, do:

- [ ] **Step 1: Read the C source.** Note all `static` helpers (translate as anonymous-namespace or `static` in the `.cpp`) and the public `decode_<format>_row` entry (goes in `namespace zxing`).
- [ ] **Step 2: Translate the file.** Apply the rules in the Phase 2 preamble. The function signature `DecodeResult *decode_X_row(int row_number, const BitArray *row)` becomes `std::shared_ptr<DecodeResult> decode_X_row(int row_number, const BitArray& row)`. Replace `result_create*` with the inline `std::make_shared<DecodeResult>()` form shown above.
- [ ] **Step 3: Append to `CPP_ZXING_SRCS` in `cpp-zxing/CMakeLists.txt`** so the future `cpp_zxing` library picks it up:

  ```cmake
  list(APPEND CPP_ZXING_SRCS decode_<format>.cpp)
  ```

- [ ] **Step 4: Build the binarizer test target as a smoke compile** (`cmake --build build --target cpp_zxing_test_binarizer`). Then commit:

  ```bash
  git add cpp-zxing/decode_<format>.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 2 Task <N> — decode_<format> translation"
  ```

### Task 2.10: 1D integration test

**Files:**
- Create: `cpp-zxing/test_1d_decode_main.cpp`
- Modify: `cpp-zxing/CMakeLists.txt` — add the test target

Mirror `c-zxing/test_1d_decode_main.c`. It loads each known 1D image from `dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/`, runs `global_histogram_binarize` then `detect_1d`, asserts the decoded text matches the golden string. The C version expects exact text; mirror that.

- [ ] **Step 1: Write the test (port from `c-zxing/test_1d_decode_main.c`).** Replace `assert(strcmp(result->text, expected) == 0)` with `assert(result->text == expected)` (string compare).

- [ ] **Step 2: Wire into `cpp-zxing/CMakeLists.txt`:**

```cmake
add_executable(cpp_zxing_test_1d_decode test_1d_decode_main.cpp ${CPP_ZXING_SRCS})
zxing_configure(cpp_zxing_test_1d_decode -O0)
add_test(NAME cpp_zxing_1d_decode COMMAND cpp_zxing_test_1d_decode
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_zxing_1d_decode PROPERTIES LABELS "unit")
```

- [ ] **Step 3: Build and run**

```bash
cmake --build build --target cpp_zxing_test_1d_decode 2>&1 | tail -10
ctest --test-dir build -R cpp_zxing_1d_decode --output-on-failure
```

Expected: PASS for every code that's expected to decode in the C version's test (or SKIP per-image where the dataset is absent).

- [ ] **Step 4: Commit**

```bash
git add cpp-zxing/test_1d_decode_main.cpp cpp-zxing/CMakeLists.txt
git commit -m "feat(cpp-zxing): Phase 2 Task 10 — 1D integration test"
```

### Task 2.11: Phase 2 exit gate

- [ ] **Run all `cpp_zxing_*` tests:**

```bash
ctest --test-dir build -L unit -R cpp_zxing_ --output-on-failure
```

Expected: all green. If any 1D decode test fails on an image where the C version succeeds, the translation has a bug — fix in the offending `decode_*.cpp` before continuing.

---

## Phase 3: 2D decoders (QR first, then DataMatrix / Aztec / PDF417 / MaxiCode)

**Why this order:** QR Code is the highest impact (most DaCapo zxing images are QR), and `decode_qr.cpp` is the largest port (1331 LOC). DataMatrix is next (812 LOC). PDF417 is next (888 LOC + uses `pdf417_tables.h` already copied). Aztec and MaxiCode are stubs in the C version — translate them as stubs too.

The translation rules add:

| C version | C++ version |
|---|---|
| `FinderPattern patterns[MAX_FINDER_PATTERNS]; int count;` (fixed array) | `std::vector<FinderPattern> patterns;` — push_back, no fixed cap. Heap-allocated, **counted by alloc_track**. |
| `int *codewords = malloc(n*sizeof(int))` | `std::vector<int> codewords(n)` |
| `Decoder` / `BitMatrixParser` local stack structs | promote to `std::make_shared<Decoder>()` / `std::make_shared<BitMatrixParser>()` if they're more than ~8 fields, otherwise leave as automatic locals (stack). The intent is to **mirror Java's per-decode allocations**, not to wrap every value. The thumb-rule: if Java's source has it as a `new` allocation, we heap-allocate it; if Java has it as an instance field of an outer class, leave it where it lives. |
| `FormatInformation` / `VersionInformation` static data + per-decode instance | per-decode instance becomes `std::make_shared<FormatInformation>(...)` to match Java's `new FormatInformation(...)`. |
| Returns `BitMatrix *` from sample-grid functions | returns `std::shared_ptr<BitMatrix>` |

### Task 3.1: decode_qr.cpp (LARGEST — split into two passes)

**Files:**
- Create: `cpp-zxing/decode_qr.cpp`

Because `decode_qr.c` is 1331 LOC, do it in two commits to keep code-review surface area manageable:

#### Task 3.1a: Static tables + helpers + Detector half

- [ ] **Step 1: Translate the static QR_VERSIONS table (lines 54-175 in `c-zxing/decode_qr.c`) verbatim.** It's pure data; just paste it inside `namespace zxing { namespace { ... } }` to give it internal linkage.
- [ ] **Step 2: Translate the format/version-info decoders, data masks, finder pattern finder, and detector** (everything in `c-zxing/decode_qr.c` up to but not including `class Decoder` or the entry point). Apply the rules above. Replace fixed-size `FinderPattern patterns[128]` with `std::vector<FinderPattern>`.
- [ ] **Step 3: Append `decode_qr.cpp` to `CPP_ZXING_SRCS`.**
- [ ] **Step 4: Smoke compile:** `cmake --build build --target cpp_zxing_test_binarizer 2>&1 | tail -5`. Expect linker errors about `decode_qr` itself (no public symbol yet) — that's fine; just confirm the file parses.
- [ ] **Step 5: Commit.**

  ```bash
  git add cpp-zxing/decode_qr.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 3 Task 1a — QR decoder static tables + detector"
  ```

#### Task 3.1b: Decoder + entry point

- [ ] **Step 1: Translate the remaining QR decoder code:** `BitMatrixParser`, `Decoder`, `DataBlock`, `DecodedBitStreamParser`, and the public `decode_qr` entry point. Use `std::vector<int>` for codewords arrays, `std::vector<DataBlock>` for blocks, `std::string` for text accumulation.
- [ ] **Step 2: Compile:** `cmake --build build --target cpp_zxing_test_binarizer 2>&1 | tail -10`. Expect success now (the `decode_qr` symbol resolves).
- [ ] **Step 3: Commit.**

  ```bash
  git add cpp-zxing/decode_qr.cpp
  git commit -m "feat(cpp-zxing): Phase 3 Task 1b — QR decoder + entry point"
  ```

### Task 3.2: decode_datamatrix.cpp

**Files:**
- Create: `cpp-zxing/decode_datamatrix.cpp`

Same approach as 3.1 but smaller (812 LOC). Single commit unless it grows past ~600 lines added.

- [ ] **Step 1: Translate `c-zxing/decode_datamatrix.c`** following the rules.
- [ ] **Step 2: Append to `CPP_ZXING_SRCS`.**
- [ ] **Step 3: Build.** `cmake --build build --target cpp_zxing_test_binarizer 2>&1 | tail -5`.
- [ ] **Step 4: Commit.**

  ```bash
  git add cpp-zxing/decode_datamatrix.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 3 Task 2 — DataMatrix decoder"
  ```

### Task 3.3: decode_pdf417.cpp

Same shape as 3.2. PDF417 uses `pdf417_tables.h` (already copied in Task 1.2). Single commit.

- [ ] Steps 1-4 (translate, wire, build, commit).

  ```bash
  git commit -m "feat(cpp-zxing): Phase 3 Task 3 — PDF417 decoder"
  ```

### Task 3.4: decode_aztec.cpp (stub)

The C version is 20 lines and returns `NULL`. The C++ version is the same shape:

```cpp
#include "zxing.hpp"
namespace zxing {
std::shared_ptr<DecodeResult> decode_aztec(const BitMatrix& matrix, const DecodeHints& hints) {
    (void)matrix; (void)hints;
    return nullptr;  // not implemented — no Aztec test images in benchmark dataset
}
}
```

- [ ] **Steps 1-4: write, wire, build, commit.**

  ```bash
  git commit -m "feat(cpp-zxing): Phase 3 Task 4 — Aztec stub (mirrors c-zxing)"
  ```

### Task 3.5: decode_maxicode.cpp (stub)

Same as 3.4 — the C version is also a stub returning `NULL`. Translate identically.

- [ ] **Steps 1-4.**

  ```bash
  git commit -m "feat(cpp-zxing): Phase 3 Task 5 — MaxiCode stub (mirrors c-zxing)"
  ```

### Task 3.6: 2D integration test

**Files:**
- Create: `cpp-zxing/test_2d_decode_main.cpp`

Port `c-zxing/test_2d_decode_main.c`. Same shape as Task 2.10 but with QR / DataMatrix images. Test target wired the same way.

- [ ] **Step 1: Translate the test.** `BitMatrix *bm = hybrid_binarize(src)` becomes `auto bm = hybrid_binarize(*src)`. `bm_flip_all(bm)` becomes `bm->flip_all()`. `result->text` is now `std::string`, so `strcmp(result->text, expected) == 0` becomes `result->text == expected`.

- [ ] **Step 2: Wire test target into CMakeLists** (same pattern as Task 2.10).

- [ ] **Step 3: Build and run.**

```bash
cmake --build build --target cpp_zxing_test_2d_decode 2>&1 | tail -10
ctest --test-dir build -R cpp_zxing_2d_decode --output-on-failure
```

- [ ] **Step 4: Commit.**

  ```bash
  git commit -m "feat(cpp-zxing): Phase 3 Task 6 — 2D integration test"
  ```

### Task 3.7: Phase 3 exit gate

- [ ] **Run full ctest:**

```bash
ctest --test-dir build -L unit -R cpp_zxing_ --output-on-failure
```

Expected: all `cpp_zxing_*` tests green. If a QR or DataMatrix image decodes in `c-zxing/test_2d_decode_main` but fails in `cpp_zxing_test_2d_decode`, the translation introduced a regression — bisect via `git log` of Tasks 3.1–3.5 to find which file.

---

## Phase 4: Reed-Solomon + GaloisField

**Why now (not Phase 1):** Phases 2 and 3 reference `gf_*` and `rs_decode` symbols, but the QR/DataMatrix/PDF417 decoders only call them via the function pointers from Phase 3. As long as the `cpp-zxing` library has unresolved references during Phase 2/3 builds, that's fine — the Phase 2/3 unit tests don't exercise those code paths. Phase 4 closes the references before the Phase 5 integration test runs the full pipeline.

### Task 4.1: reed_solomon.cpp

**Files:**
- Create: `cpp-zxing/reed_solomon.cpp`
- Modify: `cpp-zxing/CMakeLists.txt`

Translate `c-zxing/reed_solomon.c` (726 LOC). Same algorithm. Translation rules:

| C version | C++ version |
|---|---|
| `GaloisField *gf_create(...)` returning malloc'd `GaloisField` | returns a fresh-allocated singleton via `new` once and stores in a static pointer (matching the C version's lazy-init pattern). The singletons themselves are not allocation-fidelity-critical (they live for the program's lifetime). |
| `int *exp_table = malloc(...)` inside `GaloisField` | `std::vector<int> exp_table` member. |
| `int *received` and `int *coefficients` arrays passed around | `std::vector<int>&` parameters. |
| `GenericGFPoly` is a struct holding `int *coefficients` + `int len` | C++ struct holding `std::vector<int> coefficients` (length implicit). |

The signature change for `rs_decode`:

```cpp
// before (C):  int rs_decode(const GaloisField *gf, int *received, int len, int num_ec);
// after (C++): int rs_decode(const GaloisField* gf, std::vector<int>& received, int num_ec);
//              (length comes from received.size())
```

Likewise `rs_decode_pdf417`. Update callers in `decode_qr.cpp`, `decode_datamatrix.cpp`, `decode_pdf417.cpp` to pass `std::vector<int>&` (they already use `std::vector<int>` per Phase 3 rules, so no extra wrapping is needed).

- [ ] **Step 1: Translate `c-zxing/reed_solomon.c`** following the rules.

- [ ] **Step 2: Wire into CMakeLists** — `list(APPEND CPP_ZXING_SRCS reed_solomon.cpp)`.

- [ ] **Step 3: Update callers in `decode_qr.cpp` / `decode_datamatrix.cpp` / `decode_pdf417.cpp`** if they were passing raw `int*, int len` (they shouldn't be, per Phase 3 rules, but verify).

- [ ] **Step 4: Build the test_2d_decode target — full link of cpp-zxing library:**

```bash
cmake --build build --target cpp_zxing_test_2d_decode 2>&1 | tail -10
```

Expected: clean build. The `gf_*` and `rs_decode` symbols now resolve.

- [ ] **Step 5: Commit.**

  ```bash
  git add cpp-zxing/reed_solomon.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 4 Task 1 — Reed-Solomon + GaloisField"
  ```

### Task 4.2: Reed-Solomon unit test

**Files:**
- Create: `cpp-zxing/test_reed_solomon_main.cpp`

Port `c-zxing/test_reed_solomon_main.c`. The C version exercises decode of a known-good codeword followed by intentional bit flips. Same in C++; replace `int received[]` with `std::vector<int> received{...}` and update `rs_decode` calls to drop the length parameter.

- [ ] **Step 1: Port the test.**
- [ ] **Step 2: Wire into `cpp-zxing/CMakeLists.txt`:**

```cmake
add_executable(cpp_zxing_test_reed_solomon test_reed_solomon_main.cpp
               reed_solomon.cpp bit_matrix.cpp)
zxing_configure(cpp_zxing_test_reed_solomon -O0)
add_test(NAME cpp_zxing_reed_solomon COMMAND cpp_zxing_test_reed_solomon
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_zxing_reed_solomon PROPERTIES LABELS "unit")
```

- [ ] **Step 3: Build and run.**

```bash
cmake --build build --target cpp_zxing_test_reed_solomon 2>&1 | tail -10
ctest --test-dir build -R cpp_zxing_reed_solomon --output-on-failure
```

Expected: PASS.

- [ ] **Step 4: Commit.**

  ```bash
  git add cpp-zxing/test_reed_solomon_main.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 4 Task 2 — Reed-Solomon unit test"
  ```

### Task 4.3: Phase 4 exit gate

- [ ] **Run all unit tests:**

```bash
ctest --test-dir build -L unit -R cpp_zxing_ --output-on-failure
```

Expected: all green, including the 2D integration test (which now exercises the real Reed-Solomon path inside the QR / DataMatrix decoders).

---

## Phase 5: multi_format_reader integration + main + alloc-fidelity validation

### Task 5.1: multi_format_reader.cpp

**Files:**
- Create: `cpp-zxing/multi_format_reader.cpp`

Port `c-zxing/multi_format_reader.c`. **Critical for fidelity:** every `binarizer_create` / `binary_bitmap_create` / `reader_create` call in the C version becomes a `std::make_shared<...>` call in C++ (or a `std::vector` push_back), so the same per-decode wrapper allocations happen — they're what matches Java's `new MultiFormatReader()` / `new BinaryBitmap(new HybridBinarizer(source))` pattern.

The C wrapper structs (`Binarizer`, `BinaryBitmap`, `Reader`, `MultiFormatOneDReader`) move into `cpp-zxing/zxing.hpp` as plain structs (no virtuals). Allocation goes via `std::shared_ptr` — drop the `binarizer_free` etc. helpers entirely; the `shared_ptr` destructors run when the function returns, mirroring Java GC.

Append to `cpp-zxing/zxing.hpp` (inside `namespace zxing`):

```cpp
struct Binarizer {
    int type;                         // 0 = Hybrid, 1 = GlobalHistogram
    const LuminanceSource* source;
};
struct BinaryBitmap {
    std::shared_ptr<Binarizer> binarizer;
};
enum class ReaderType {
    MULTI_ONE_D, QR_CODE, DATA_MATRIX, AZTEC, PDF417, MAXICODE
};
struct Reader {
    ReaderType type;
};
struct MultiFormatOneDReader {
    std::vector<std::shared_ptr<Reader>> subreaders;
};
```

- [ ] **Step 1: Append the wrapper struct decls to `cpp-zxing/zxing.hpp`.** (Re-verify it parses with the same `clang++ -fsyntax-only` invocation from Task 1.3.)

- [ ] **Step 2: Translate `c-zxing/multi_format_reader.c` to `cpp-zxing/multi_format_reader.cpp`.** Apply the rules. The control flow is unchanged. The `multi_one_d_reader_create(hints)` helper becomes a free function that returns `std::shared_ptr<MultiFormatOneDReader>`, populated with one `std::make_shared<Reader>(ReaderType::MULTI_ONE_D)` per enabled 1D format. After `decode_*` returns, the wrapper `shared_ptr`s drop out of scope automatically — no `*_free` calls.

- [ ] **Step 3: Wire into `cpp-zxing/CMakeLists.txt`:**

```cmake
list(APPEND CPP_ZXING_SRCS multi_format_reader.cpp)
```

- [ ] **Step 4: Smoke compile.**

```bash
cmake --build build --target cpp_zxing_test_2d_decode 2>&1 | tail -5
```

- [ ] **Step 5: Commit.**

  ```bash
  git add cpp-zxing/zxing.hpp cpp-zxing/multi_format_reader.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 5 Task 1 — multi_format_reader with shared_ptr wrappers"
  ```

### Task 5.2: main.cpp + workload counter wiring

**Files:**
- Create: `cpp-zxing/main.cpp`

`main.cpp` mirrors `c-zxing/zxing.c` but replaces argv parsing with the existing `bench::parse_args` helper (`cpp-common/bench_driver.hpp`). The `decode_worker` thread function stays mostly the same; replace raw `pthread_t` / `pthread_create` with `std::thread` and a `std::vector<std::thread>`. The `success_count` / `file_cursor` atomics translate to `std::atomic<int>`. Workload counters (`wl_images_processed`, `wl_decode_attempts`, `wl_decode_successes`) are defined here:

```cpp
namespace zxing {
std::atomic<long> wl_images_processed{0};
std::atomic<long> wl_decode_attempts{0};
std::atomic<long> wl_decode_successes{0};
}
```

The `--alloc-stats` flag delegates to the existing `print_alloc_stats(stderr)` and `print_t1_t3_agreement(stderr)` from `cpp-common`. Per-image `.txt` dumping (`--dump-results`) and TSV emission (`--emit-oracle-tsv`) translate verbatim — they're file I/O, not allocation-critical.

- [ ] **Step 1: Write `cpp-zxing/main.cpp`** mirroring `c-zxing/zxing.c`'s structure. Use `bench::parse_args` for the standard flags (`-s`, `-i`, `-o`, `-n`, `-t`, `--alloc-stats`); add custom flag parsing for `--try-harder`, `--dump-results`, `--workload-stats`, `--emit-oracle-tsv` after the bench parser returns. Define `preset_to_path`:

```cpp
static const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "../dacapo-23.11-MR2-chopin/dat/zxing/benchmark";
    if (!std::strcmp(size, "default")) return "../dacapo-23.11-MR2-chopin/dat/zxing";
    return nullptr;
}
```

(`bench::parse_args` will resolve `-s small` to the benchmark directory via this preset.)

- [ ] **Step 2: Wire the executable into `cpp-zxing/CMakeLists.txt` — and add allocator variants:**

```cmake
add_library(cpp_zxing_core STATIC ${CPP_ZXING_SRCS})
target_include_directories(cpp_zxing_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_zxing_core PUBLIC
    cpp_common_alloc_track cpp_common_mallinfo_check Threads::Threads m)
target_compile_options(cpp_zxing_core PRIVATE ${CPP_ZXING_WARNINGS} -O2)

add_executable(cpp_zxing main.cpp)
zxing_configure(cpp_zxing -O2)
target_link_libraries(cpp_zxing PRIVATE cpp_zxing_core)

# Optimisation sensitivity
add_executable(cpp_zxing_O0 main.cpp ${CPP_ZXING_SRCS})
zxing_configure(cpp_zxing_O0 -O0)

add_executable(cpp_zxing_O3 main.cpp ${CPP_ZXING_SRCS})
zxing_configure(cpp_zxing_O3 -O3)

# Allocator variants — the helper in cmake/AllocatorVariants.cmake adds
# tcmalloc/mimalloc/jemalloc executables when the libraries are present.
add_allocator_variants(cpp_zxing SRCS main.cpp ${CPP_ZXING_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check Threads::Threads m)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET cpp_zxing_${var})
    set_target_properties(cpp_zxing_${var} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(cpp_zxing_${var} PRIVATE ${CPP_ZXING_WARNINGS} -O2)
  endif()
endforeach()
```

- [ ] **Step 3: Build all variants.**

```bash
cmake --build build --target cpp_zxing 2>&1 | tail -10
cmake --build build --target cpp_zxing_O0 cpp_zxing_O3 2>&1 | tail -5
```

Expected: clean builds. The binary lives at `cpp-zxing/cpp_zxing`.

- [ ] **Step 4: Smoke run.**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing
./cpp_zxing -s small 2>&1 | tail -10
```

Expected: prints "Decoded N files out of 22 successfully (P%)" with N matching what `c-zxing` reports for the same dataset (≥ 18/22 per `zxing_small_fidelity_block.md`).

- [ ] **Step 5: Commit.**

  ```bash
  git add cpp-zxing/main.cpp cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 5 Task 2 — main entry + allocator variants"
  ```

### Task 5.3: Equivalence test (cpp-zxing vs Java golden)

**Files:**
- Create: `cpp-zxing/test_cpp_zxing_equivalence.py`
- Modify: `cpp-zxing/CMakeLists.txt` — register the pytest test

The test reuses `c-zxing/golden/decode_results.tsv` (which is the Java reference). It runs `cpp_zxing -s small --dump-results`, which writes `<image>.txt` next to each input image, then compares hit/miss and decoded-text against the golden. Same gates as `c-zxing/test_zxing_equivalence.py`: ≥ 90 % hit/miss agreement, ≥ 90 % text match.

- [ ] **Step 1: Write the test (start from a copy of `c-zxing/test_zxing_equivalence.py`):**

```python
"""Equivalence: cpp-zxing vs Java ZXing, reusing c-zxing's golden TSV."""
import csv, subprocess, pytest
from pathlib import Path

SCRIPT_DIR = Path(__file__).parent
DACAPO     = SCRIPT_DIR.parent / "dacapo-23.11-MR2-chopin"
GOLDEN_TSV = SCRIPT_DIR.parent / "c-zxing" / "golden" / "decode_results.tsv"
DATA_DIR   = DACAPO / "dat" / "zxing" / "benchmark"

HIT_MISS_AGREEMENT_MIN = 0.90
TEXT_MATCH_MIN         = 0.90


def _ensure_cpp_results():
    binary = SCRIPT_DIR / "cpp_zxing"
    assert binary.exists(), "build cpp_zxing first: cmake --build build --target cpp_zxing"
    subprocess.run([str(binary), "-s", "small", "--dump-results"],
                   cwd=str(SCRIPT_DIR), check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def _make_key(filepath):
    p = Path(filepath)
    return f"{p.parent.name}/{p.stem}"


def _parse_golden():
    results = {}
    with open(GOLDEN_TSV) as f:
        reader = csv.DictReader(f, delimiter='\t')
        for row in reader:
            key = _make_key(row['filepath'])
            text = (row['text']
                    .replace('\\n', '\n').replace('\\t', '\t').replace('\\r', '\r'))
            while text.endswith('\n') or text.endswith('\r'):
                text = text[:-1]
            results[key] = {
                'format': row['format'],
                'text':   text,
                'found':  row['format'] not in ('NOT_FOUND', 'LOAD_ERROR'),
            }
    return results


def _parse_cpp_results():
    results = {}
    for img in DATA_DIR.rglob("*"):
        if img.suffix.lower() in ('.jpg', '.jpeg', '.png', '.gif', '.bmp'):
            key = _make_key(img)
            txt = img.with_suffix('.txt')
            if txt.exists():
                text = txt.read_text(newline='')
                while text.endswith('\n') or text.endswith('\r'):
                    text = text[:-1]
                results[key] = {'text': text, 'found': True}
            else:
                results[key] = {'text': '', 'found': False}
    return results


@pytest.fixture(scope="module")
def results():
    _ensure_cpp_results()
    java = _parse_golden()
    cpp = _parse_cpp_results()
    for txt in DATA_DIR.rglob("*.txt"):
        txt.unlink()
    return java, cpp


def test_decode_count(results):
    java, cpp = results
    assert len(java) == len(cpp), f"Java {len(java)} vs cpp {len(cpp)}"


def test_hit_miss_agreement(results):
    java, cpp = results
    common = set(java.keys()) & set(cpp.keys())
    agree = sum(1 for k in common if java[k]['found'] == cpp[k]['found'])
    ratio = agree / len(common) if common else 0
    print(f"\nHit/miss agreement: {agree}/{len(common)} = {ratio:.1%}")
    for k in sorted(common):
        if java[k]['found'] != cpp[k]['found']:
            print(f"  {k}: Java={'F' if java[k]['found'] else 'M'}, "
                  f"cpp={'F' if cpp[k]['found'] else 'M'}")
    assert ratio >= HIT_MISS_AGREEMENT_MIN


def test_decoded_text_match(results):
    java, cpp = results
    common = set(java.keys()) & set(cpp.keys())
    both = [k for k in common if java[k]['found'] and cpp[k]['found']]
    if not both:
        pytest.skip("No images decoded by both")
    matches = sum(1 for k in both if java[k]['text'] == cpp[k]['text'])
    ratio = matches / len(both)
    print(f"\nText match: {matches}/{len(both)} = {ratio:.1%}")
    for k in sorted(both):
        if java[k]['text'] != cpp[k]['text']:
            print(f"  {k}: Java='{java[k]['text'][:50]}', cpp='{cpp[k]['text'][:50]}'")
    assert ratio >= TEXT_MATCH_MIN
```

- [ ] **Step 2: Append the equivalence test to `cpp-zxing/CMakeLists.txt`:**

```cmake
add_test(
    NAME    cpp_zxing_equivalence
    COMMAND pytest -x -q test_cpp_zxing_equivalence.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)
set_tests_properties(cpp_zxing_equivalence PROPERTIES LABELS "equivalence;slow")
```

- [ ] **Step 3: Run.**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
ctest --test-dir build -R cpp_zxing_equivalence --output-on-failure
```

Expected: PASS — both gates ≥ 90 %. If hit/miss is < 90 %, a 2D decoder is regressed; if text-match is < 90 %, the decoded-bitstream parser has a translation bug. Bisect via `git log` of Phase 3 tasks.

- [ ] **Step 4: Commit.**

  ```bash
  git add cpp-zxing/test_cpp_zxing_equivalence.py cpp-zxing/CMakeLists.txt
  git commit -m "feat(cpp-zxing): Phase 5 Task 3 — equivalence test vs Java golden"
  ```

### Task 5.4: Allocation-fidelity measurement + scorecard

**Files:**
- Create: `benchmarks/perf_harness/results_alloc_fidelity/cpp_zxing_small_fidelity_block.md`

Goal: confirm `cpp_zxing -s small --alloc-stats` reports byte and RSS numbers within ≤ 2× of Java's 99 MB / 99 MB (i.e. ≥ ~50 MB allocated and reasonable RSS), as opposed to `c-zxing`'s 4.63 MB / 2.59 MB.

- [ ] **Step 1: Run cpp_zxing with allocation stats locally.**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-zxing
./cpp_zxing -s small --alloc-stats 2>&1 | tee /tmp/cpp_zxing_alloc_local.txt | tail -40
```

Expected output (from `cpp_common_alloc_track`'s `print_alloc_stats`): `alloc_count = ...`, `alloc_bytes = ...`, plus per-bucket histogram. Record both numbers.

- [ ] **Step 2: Run on the Linux benchmark host for the authoritative measurement.**

User memory: `ec2-user@54.91.131.67` (a1.metal) is one of the bare-metal hosts. Replicate the same `--alloc-stats` invocation there. Record the result.

- [ ] **Step 3: Capture peak RSS.**

```bash
# On the Linux host:
/usr/bin/time -v ./cpp_zxing -s small --alloc-stats 2>&1 | grep -E 'Maximum resident|alloc_'
```

Record the `Maximum resident set size`.

- [ ] **Step 4: Write the scorecard** at `perf_harness/results_alloc_fidelity/cpp_zxing_small_fidelity_block.md`:

```markdown
## Allocation Pressure (vs Java DaCapo, small size)

Captured via `cpp_common_alloc_track` + `/usr/bin/time -v` on ip-172-31-24-155,
openjdk version "21.0.10" 2026-01-20.

| Metric         | cpp-zxing   | c-zxing | Java     | cpp/Java |
|----------------|------------:|--------:|---------:|---------:|
| Allocated bytes | <fill MB>  | 4.63 MB | 99.00 MB | <ratio>× |
| Peak RSS / heap | <fill MB>  | 2.59 MB | 99.00 MB | <ratio>× |

**Verdict:** <pass / flagged>. Target ≤ 2× — see plan
`docs/superpowers/plans/2026-04-28-cpp-zxing-port.md`.

The cpp port mirrors Java's per-decode allocation pattern: BitMatrix clones on
rotation/flip retry paths (std::shared_ptr<BitMatrix>), GridSampler output
matrices, finder-pattern std::vector<FinderPattern>, codewords std::vector<int>,
FormatInformation/VersionInformation as std::make_shared, Result.text via
std::string accumulation, plus per-decode wrapper allocations (Binarizer,
BinaryBitmap, Reader pool). c-zxing reuses these; cpp-zxing allocates per call.
```

- [ ] **Step 5: Commit the scorecard.**

  ```bash
  git add perf_harness/results_alloc_fidelity/cpp_zxing_small_fidelity_block.md
  git commit -m "docs(cpp-zxing): Phase 5 Task 4 — allocation fidelity scorecard"
  ```

### Task 5.5: Wire cpp-zxing into perf_harness/benchmarks.yaml

**Files:**
- Modify: `benchmarks/perf_harness/benchmarks.yaml` — add a `zxing-cpp` entry

Mirror the existing `lusearch-cpp` block (lines 240-267). Use the same allocator-variant set and the same Java mapping. The cpp port currently supports only `small` (default-size decoders for Aztec/MaxiCode are stubs).

- [ ] **Step 1: Append after the existing `zxing` entry (around line 238) — or wherever the cpp ports cluster (around the `lusearch-cpp` / `biojava-cpp-a1` entries):**

```yaml
- name: zxing-cpp
  tags: [core, cpp-port]
  description: "ZXing barcode decoder — C++ shared_ptr port; small size only (22 images)"
  fidelity_notes: >
    small size: cpp-zxing decodes ≥ 18/22 images, matching c-zxing/Java.
    default size excluded: Aztec/MaxiCode decoders are stubs (mirrors c-zxing).
  c:
    cwd: cpp-zxing
    binary: ./cpp_zxing
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
  java:
    dacapo_name: zxing
    warmup_iterations:
      small: 1
    oracle_csv: "../oracles/zxing_{size}_liveness.csv"
    heap_sweep_multipliers: [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    expected_seconds:
      small: 10
```

- [ ] **Step 2: Verify perf_harness can list the new entry.**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
python3 -c "import yaml; d=yaml.safe_load(open('perf_harness/benchmarks.yaml')); print([b['name'] for b in d if b['name'].startswith('zxing')])"
```

Expected: `['zxing', 'zxing-cpp']`.

- [ ] **Step 3: Commit.**

  ```bash
  git add perf_harness/benchmarks.yaml
  git commit -m "feat(perf_harness): register cpp-zxing benchmark entry"
  ```

### Task 5.6: Phase 5 exit gate — full plan acceptance

- [ ] **Step 1: Full ctest green for `cpp_zxing_*`.**

```bash
ctest --test-dir build -R cpp_zxing_ --output-on-failure
```

Expected: every cpp-zxing test passes (unit + equivalence).

- [ ] **Step 2: Allocation-fidelity scorecard reports ≤ 2× ratio vs Java for allocated bytes** (per Task 5.4 measurement). If not, the port is allocating too few bytes — likely a missed translation site (e.g. a fixed `int counters[N]` left as a stack array instead of `std::vector<int>(N)`). Bisect by reverting Phase 3 tasks one at a time and remeasuring.

- [ ] **Step 3: Decode rate matches `c-zxing` on small dataset** (≥ 18/22). If not, a decoder regression slipped past the 90 %-gate equivalence test — file an issue and revert the offending Phase 3 task.

- [ ] **Step 4: No commit** — the gate is a check, not a code change.

---

## Stop conditions (when to abort the plan)

- **Equivalence < 90 % at end of Phase 2:** a 1D decoder is fundamentally broken. Stop, re-translate the broken file from scratch.
- **Equivalence < 90 % at end of Phase 3:** a 2D decoder regression. Bisect Tasks 3.1–3.5; revert and re-translate the broken file.
- **Allocation ratio still > 5× Java at end of Task 5.4:** The plan's premise (`std::shared_ptr` + `std::vector` would close the gap) is wrong. Open a follow-up plan to identify the missing per-decode allocation sites — likely candidates: per-block Reed-Solomon poly objects, per-row decode-state objects, per-image `Reader` instances that aren't being created.

## Self-review (run BEFORE handing off to subagents)

Per the writing-plans skill — checked once, fix inline, then move on.

1. **Spec coverage.** The user's spec called out:
   - BitMatrix copies on rotation/transposition retry paths ✓ (Task 1.4 — `bm_rotate90` / `bm_rotate180` / `bm_mirror` return fresh `std::shared_ptr<BitMatrix>`)
   - GridSampler output BitMatrix per decode attempt ✓ (Task 3.1b — sampling functions return `shared_ptr<BitMatrix>`)
   - Detector finder pattern candidates (`std::vector<FinderPatternPtr>`) ✓ (Task 3.1a — translation rule replaces fixed array with `std::vector<FinderPattern>`)
   - Decoder codewords array, EC blocks, FormatInformation, VersionInformation as heap objects ✓ (Phase 3 translation rules table)
   - Result.text accumulation via std::string ✓ (zxing.hpp: `std::string text;`)
   - a1-style (no vtables, no virtual dispatch) ✓ (Operating principle 2; structs are plain)
   - 5 phases, c-biojava/a1/CMakeLists.txt as template ✓ (Task 1.1 mirrors it)
   - Link cpp_common_alloc_track + cpp_common_mallinfo_check + m, tests labeled "unit" ✓ (zxing_configure helper)
2. **Placeholder scan.** No "TBD", "implement later", "appropriate error handling", or "similar to" references. Tasks 2.2–2.9 use a templated form that explicitly enumerates the eight files and the four steps each — the steps are repeated in the bullet list, not deferred to "see Task 2.1".
3. **Type consistency.** `BitMatrix` is constructed `BitMatrix(int w, int h)` everywhere (Task 1.3 header decl, Task 1.4 impl, Task 1.6 test). `bm_rotate90` returns `std::shared_ptr<BitMatrix>` everywhere (Task 1.3 decl, Task 1.4 impl, Task 1.6 test). `decode_*_row` returns `std::shared_ptr<DecodeResult>` everywhere. `rs_decode` takes `std::vector<int>&` (no length param) — Tasks 4.1 and 4.2 agree, and Phase 3 callers' rules in Phase 3 preamble specify `std::vector<int>` for codewords, so 4.1 Step 3 only verifies; no signature mismatch should occur.

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-04-28-cpp-zxing-port.md`. Two execution options:

1. **Subagent-Driven (recommended)** — Dispatch a fresh subagent per task, review between tasks, fast iteration. Good fit because tasks 2.2–2.9 are independent translation jobs that can run in parallel.

2. **Inline Execution** — Execute tasks in this session using `superpowers:executing-plans`, batch execution with checkpoints.

**Which approach?**
