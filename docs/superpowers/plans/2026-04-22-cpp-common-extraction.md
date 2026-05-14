# cpp-common Extraction from cpp-biojava — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Extract the T1 alloc tracker, T3 mallinfo check, and shared arg-parsing driver out of `cpp-biojava/` into a new `cpp-common/` directory so future `cpp-<bench>` ports can reuse them, without breaking the cpp-biojava pilot's correctness or measurement gates.

**Architecture:** `cpp-common/` becomes a static-library + header-only layer. Current `cpp-biojava/alloc_track.{cpp,hpp}` is split into two concerns: `cpp-common/alloc_track.{cpp,hpp}` (T1 `operator new`/`delete` counters + bucket histogram) and `cpp-common/mallinfo_check.{cpp,hpp}` (T3 `mallinfo2` reader + T1↔T3 agreement print). A new header-only `cpp-common/bench_driver.hpp` factors out the duplicated argv parser (`-s`/`-i`/`-o`/`-n`/`-t`/`--alloc-stats`) from `cpp-biojava/a1/main.cpp` and `cpp-biojava/a3/Main.cpp`. `cpp-biojava/a1` and `cpp-biojava/a3` switch from linking `cpp_biojava_alloc_track` to linking `cpp_common_alloc_track` + `cpp_common_mallinfo_check`. The old `cpp-biojava/alloc_track.*` files are deleted. Byte-identical equivalence tests (`test_biojava_a{1,3}_equivalence.py`) and the alloc-tracker unit test must continue to pass at every step.

**Tech Stack:** C++17, CMake 3.16+, ctest, pytest. Compilers: GCC on Linux, Clang on macOS. Existing `cmake/AllocatorVariants.cmake` and `benchmarks/CMakeLists.txt`.

**Reference files to keep open during execution:**
- `cpp-biojava/alloc_track.hpp` and `.cpp` — source of the extraction
- `cpp-biojava/test_alloc_track_main.cpp` — template for new tests
- `cpp-biojava/a1/main.cpp` and `cpp-biojava/a3/Main.cpp` — argv-parsing duplication
- `cpp-biojava/CMakeLists.txt`, `cpp-biojava/a1/CMakeLists.txt`, `cpp-biojava/a3/CMakeLists.txt` — CMake targets to adjust
- `CMakeLists.txt` (top-level) — add `cpp-common` to the `foreach(_bench …)` guard
- `cpp-biojava/run_pilot_sweep.sh` — final validation harness

---

## File structure after this plan

**Created:**
- `cpp-common/alloc_track.hpp` — T1 declarations (counters, `size_to_bucket`, `print_alloc_stats`)
- `cpp-common/alloc_track.cpp` — T1 implementation (`operator new`/`delete` overrides + counters)
- `cpp-common/mallinfo_check.hpp` — T3 declarations (`get_mallinfo_total_bytes`, `print_mallinfo_summary`, `print_t1_t3_agreement`)
- `cpp-common/mallinfo_check.cpp` — T3 implementation
- `cpp-common/bench_driver.hpp` — header-only `bench::parse_args` + `bench::Args`
- `cpp-common/test_alloc_track_main.cpp` — unit test for T1 tracker
- `cpp-common/test_mallinfo_check_main.cpp` — unit test for T3 reader + agreement print
- `cpp-common/test_bench_driver_main.cpp` — unit test for `bench::parse_args`
- `cpp-common/CMakeLists.txt` — declares `cpp_common_alloc_track`, `cpp_common_mallinfo_check` static libs and the three test executables
- `docs/superpowers/plans/2026-04-22-cpp-common-extraction.md` — this file

**Modified:**
- `CMakeLists.txt` (top-level) — add `cpp-common` to the guarded `foreach(_bench …)` list
- `cpp-biojava/CMakeLists.txt` — remove `cpp_biojava_alloc_track` target and the old alloc-tracker test; keep only the two `add_subdirectory` calls and shared warnings
- `cpp-biojava/a1/CMakeLists.txt` — replace `cpp_biojava_alloc_track` with `cpp_common_alloc_track` + `cpp_common_mallinfo_check` in `a1_configure`
- `cpp-biojava/a3/CMakeLists.txt` — same substitution in `a3_configure` and the `test_compound_interning` executable
- `cpp-biojava/a1/main.cpp` — replace the manual `for (int i = 1; i < argc; i++)` block with `bench::parse_args`; `#include "bench_driver.hpp"` and `#include "mallinfo_check.hpp"`
- `cpp-biojava/a3/Main.cpp` — same substitution

**Deleted:**
- `cpp-biojava/alloc_track.hpp`
- `cpp-biojava/alloc_track.cpp`
- `cpp-biojava/test_alloc_track_main.cpp`

---

## Task 1: Scaffold `cpp-common/` directory and CMake entry

**Files:**
- Create: `cpp-common/CMakeLists.txt`
- Modify: `CMakeLists.txt` (top-level, line 45–50)

- [ ] **Step 1: Create empty `cpp-common/` with a minimal CMakeLists.txt**

```bash
mkdir -p cpp-common
```

Write `cpp-common/CMakeLists.txt` with the shared-warnings variable only (no targets yet):

```cmake
# Shared C++17 warning flags for targets defined inside cpp-common/.
# Each cpp-<bench> port defines its own warnings variable (e.g.
# CPP_BIOJAVA_WARNINGS) — this one is only used here.
set(CPP_COMMON_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)
```

- [ ] **Step 2: Wire `cpp-common` into the top-level `CMakeLists.txt`**

Edit `CMakeLists.txt` line 45. Current:

```cmake
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-biojava)
```

Change to:

```cmake
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava)
```

`cpp-common` must come **before** `cpp-biojava` so the shared library targets exist when `cpp-biojava`'s own CMakeLists.txt is evaluated.

- [ ] **Step 3: Verify the top-level build still succeeds with the new (empty) subdirectory**

Run:

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Expected: build succeeds, no changes to any existing target output.

- [ ] **Step 4: Commit**

```bash
git add cpp-common/CMakeLists.txt CMakeLists.txt
git commit -m "cpp-common: scaffold empty subdir with shared warnings"
```

---

## Task 2: Add T1 tracker (`cpp-common/alloc_track.*`)

**Files:**
- Create: `cpp-common/alloc_track.hpp`
- Create: `cpp-common/alloc_track.cpp`
- Create: `cpp-common/test_alloc_track_main.cpp`
- Modify: `cpp-common/CMakeLists.txt`

- [ ] **Step 1: Write the T1-only header**

Create `cpp-common/alloc_track.hpp`:

```cpp
#ifndef CPP_COMMON_ALLOC_TRACK_HPP
#define CPP_COMMON_ALLOC_TRACK_HPP

#include <atomic>
#include <cstddef>
#include <cstdio>

// T1 — global operator new / delete interposer.
//
// Counters are std::atomic<long> so benchmark ports that use pthreads
// (cpp-h2, possibly cpp-sunflow / cpp-graphchi) get correct counts
// without needing their own synchronisation.

extern std::atomic<long> alloc_count;
extern std::atomic<long> alloc_bytes;
extern std::atomic<long> free_count;
extern std::atomic<long> alloc_by_bucket[8];

// Toggles recording on/off at runtime. Benchmark main() typically sets
// this to 1 only if --alloc-stats was passed, so non-stats runs pay
// no counter traffic.
extern int track_allocs;

int  size_to_bucket(std::size_t sz);
void print_alloc_stats(std::FILE* out);  // prints alloc_count / alloc_bytes / buckets

#endif
```

- [ ] **Step 2: Write the T1-only implementation**

Create `cpp-common/alloc_track.cpp`:

```cpp
#include "alloc_track.hpp"
#include <cstdlib>
#include <new>

std::atomic<long> alloc_count{0};
std::atomic<long> alloc_bytes{0};
std::atomic<long> free_count{0};
std::atomic<long> alloc_by_bucket[8]{};
int track_allocs = 0;

int size_to_bucket(std::size_t sz) {
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 512)  return 5;
    if (sz <= 1024) return 6;
    return 7;
}

namespace {
inline void record(std::size_t n) {
    if (!track_allocs) return;
    alloc_count.fetch_add(1, std::memory_order_relaxed);
    alloc_bytes.fetch_add(static_cast<long>(n), std::memory_order_relaxed);
    alloc_by_bucket[size_to_bucket(n)].fetch_add(1, std::memory_order_relaxed);
}
inline void record_free() {
    if (!track_allocs) return;
    free_count.fetch_add(1, std::memory_order_relaxed);
}
}  // namespace

void* operator new(std::size_t n) {
    record(n);
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t n) {
    record(n);
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc{};
}
void* operator new(std::size_t n, std::align_val_t al) {
    record(n);
    std::size_t align = static_cast<std::size_t>(al);
    std::size_t padded = (n + align - 1) & ~(align - 1);
    if (void* p = ::aligned_alloc(align, padded)) return p;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t n, std::align_val_t al) {
    record(n);
    std::size_t align = static_cast<std::size_t>(al);
    std::size_t padded = (n + align - 1) & ~(align - 1);
    if (void* p = ::aligned_alloc(align, padded)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept                                  { record_free(); std::free(p); }
void operator delete[](void* p) noexcept                                { record_free(); std::free(p); }
void operator delete(void* p, std::size_t) noexcept                     { record_free(); std::free(p); }
void operator delete[](void* p, std::size_t) noexcept                   { record_free(); std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept                { record_free(); std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept              { record_free(); std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept   { record_free(); std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { record_free(); std::free(p); }

void print_alloc_stats(std::FILE* out) {
    std::fprintf(out, "alloc_count=%ld alloc_bytes=%ld free_count=%ld\n",
                 alloc_count.load(), alloc_bytes.load(), free_count.load());
    static const char* labels[8] = {
        "0-16", "17-32", "33-64", "65-128",
        "129-256", "257-512", "513-1024", "1025+"
    };
    for (int i = 0; i < 8; i++)
        std::fprintf(out, "  bucket %s: %ld\n", labels[i], alloc_by_bucket[i].load());
}
```

- [ ] **Step 3: Write a failing test for T1**

Create `cpp-common/test_alloc_track_main.cpp`:

```cpp
#include "alloc_track.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // When tracking is off, allocations are not counted.
    CHECK(track_allocs == 0);
    {
        auto* p = new int[100];
        delete[] p;
    }
    CHECK(alloc_count.load() == 0);

    // When tracking is on, make_shared triggers operator new and bumps counters.
    track_allocs = 1;
    long before_c = alloc_count.load();
    long before_b = alloc_bytes.load();
    {
        auto sp = std::make_shared<int>(42);
        (void)sp;
    }
    CHECK(alloc_count.load() > before_c);
    CHECK(alloc_bytes.load() > before_b);
    CHECK(free_count.load() > 0);

    // Bucket boundaries match the documented layout.
    CHECK(size_to_bucket(1)    == 0);
    CHECK(size_to_bucket(16)   == 0);
    CHECK(size_to_bucket(17)   == 1);
    CHECK(size_to_bucket(1024) == 6);
    CHECK(size_to_bucket(1025) == 7);

    track_allocs = 0;
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 4: Add T1 library + test to `cpp-common/CMakeLists.txt`**

Append to `cpp-common/CMakeLists.txt`:

```cmake
# T1 — global operator new / delete interposer + bucket histogram.
add_library(cpp_common_alloc_track STATIC alloc_track.cpp)
target_include_directories(cpp_common_alloc_track PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_alloc_track PRIVATE ${CPP_COMMON_WARNINGS})

add_executable(cpp_common_test_alloc_track test_alloc_track_main.cpp)
target_link_libraries(cpp_common_test_alloc_track PRIVATE cpp_common_alloc_track)
target_compile_options(cpp_common_test_alloc_track PRIVATE ${CPP_COMMON_WARNINGS})
add_test(NAME cpp_common_alloc_track COMMAND cpp_common_test_alloc_track)
set_tests_properties(cpp_common_alloc_track PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and run the test**

```bash
cmake --build build -j
cd build && ctest -R cpp_common_alloc_track --output-on-failure
cd ..
```

Expected: one test passes, `OK` printed to stderr.

- [ ] **Step 6: Commit**

```bash
git add cpp-common/alloc_track.hpp cpp-common/alloc_track.cpp \
        cpp-common/test_alloc_track_main.cpp cpp-common/CMakeLists.txt
git commit -m "cpp-common: T1 alloc_track — operator new/delete interposer"
```

---

## Task 3: Add T3 checker (`cpp-common/mallinfo_check.*`)

**Files:**
- Create: `cpp-common/mallinfo_check.hpp`
- Create: `cpp-common/mallinfo_check.cpp`
- Create: `cpp-common/test_mallinfo_check_main.cpp`
- Modify: `cpp-common/CMakeLists.txt`

- [ ] **Step 1: Write the T3 header**

Create `cpp-common/mallinfo_check.hpp`:

```cpp
#ifndef CPP_COMMON_MALLINFO_CHECK_HPP
#define CPP_COMMON_MALLINFO_CHECK_HPP

#include <cstdio>

// T3 — glibc mallinfo2 reader, independent of T1.
//
// On non-glibc platforms (macOS, musl, etc.) get_mallinfo_total_bytes()
// returns 0 and the summary prints "unavailable". The T1↔T3 agreement
// check skips cleanly on those platforms.

long get_mallinfo_total_bytes();             // uordblks + hblkhd on Linux/glibc; 0 elsewhere
void print_mallinfo_summary(std::FILE* out);
void print_t1_t3_agreement(std::FILE* out);  // reads T1's alloc_bytes; flags drift >20%

#endif
```

- [ ] **Step 2: Write the T3 implementation**

Create `cpp-common/mallinfo_check.cpp`:

```cpp
#include "mallinfo_check.hpp"
#include "alloc_track.hpp"
#include <cstdlib>

#if defined(__linux__) && defined(__GLIBC__)
#  include <malloc.h>
#endif

long get_mallinfo_total_bytes() {
#if defined(__linux__) && defined(__GLIBC__)
    struct mallinfo2 mi = mallinfo2();
    return static_cast<long>(mi.uordblks) + static_cast<long>(mi.hblkhd);
#else
    return 0;
#endif
}

void print_mallinfo_summary(std::FILE* out) {
    long total = get_mallinfo_total_bytes();
    if (total > 0)
        std::fprintf(out, "mallinfo2.uordblks+hblkhd=%ld\n", total);
    else
        std::fprintf(out, "mallinfo2 unavailable on this platform\n");
}

void print_t1_t3_agreement(std::FILE* out) {
    long t1 = alloc_bytes.load();
    long t3 = get_mallinfo_total_bytes();
    if (t3 == 0) { std::fprintf(out, "T3 unavailable; skipping agreement check\n"); return; }
    if (t1 == 0) { std::fprintf(out, "T1=0; skipping agreement check\n"); return; }
    double drift = static_cast<double>(std::labs(t1 - t3)) / static_cast<double>(t1);
    std::fprintf(out, "T1=%ld T3=%ld drift=%.2f%%%s\n",
                 t1, t3, drift * 100.0,
                 drift > 0.20 ? " *** DRIFT > 20%: one of T1/T3 is undercounting ***" : "");
}
```

- [ ] **Step 3: Write a failing test for T3**

Create `cpp-common/test_mallinfo_check_main.cpp`:

```cpp
#include "alloc_track.hpp"
#include "mallinfo_check.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // On Linux/glibc, after a live allocation, mallinfo must report > 0.
    // On other platforms, the reader returns 0 and that is also OK — the
    // agreement check handles it gracefully.
    auto live = std::make_shared<std::vector<int>>(1000, 42);
    long t3 = get_mallinfo_total_bytes();
#if defined(__linux__) && defined(__GLIBC__)
    CHECK(t3 > 0);
#else
    CHECK(t3 == 0);
#endif

    // print_mallinfo_summary prints something either way (does not crash).
    print_mallinfo_summary(stderr);

    // Agreement check with T1 on: should not crash.
    track_allocs = 1;
    auto also_live = std::make_shared<int>(7);
    (void)also_live;
    print_t1_t3_agreement(stderr);
    track_allocs = 0;

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 4: Add T3 library + test to `cpp-common/CMakeLists.txt`**

Append:

```cmake
# T3 — mallinfo2 reader + T1/T3 agreement printer (depends on T1's alloc_bytes).
add_library(cpp_common_mallinfo_check STATIC mallinfo_check.cpp)
target_include_directories(cpp_common_mallinfo_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_mallinfo_check PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_common_mallinfo_check PUBLIC cpp_common_alloc_track)

add_executable(cpp_common_test_mallinfo_check test_mallinfo_check_main.cpp)
target_link_libraries(cpp_common_test_mallinfo_check PRIVATE cpp_common_mallinfo_check)
target_compile_options(cpp_common_test_mallinfo_check PRIVATE ${CPP_COMMON_WARNINGS})
add_test(NAME cpp_common_mallinfo_check COMMAND cpp_common_test_mallinfo_check)
set_tests_properties(cpp_common_mallinfo_check PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and run**

```bash
cmake --build build -j
cd build && ctest -R cpp_common_mallinfo_check --output-on-failure
cd ..
```

Expected: test passes; stderr shows either the `mallinfo2.uordblks+hblkhd=...` line (Linux) or `mallinfo2 unavailable on this platform` (macOS) followed by an agreement-check line.

- [ ] **Step 6: Commit**

```bash
git add cpp-common/mallinfo_check.hpp cpp-common/mallinfo_check.cpp \
        cpp-common/test_mallinfo_check_main.cpp cpp-common/CMakeLists.txt
git commit -m "cpp-common: T3 mallinfo_check — independent T1 agreement print"
```

---

## Task 4: Add `bench_driver.hpp` (shared argv parser)

**Files:**
- Create: `cpp-common/bench_driver.hpp`
- Create: `cpp-common/test_bench_driver_main.cpp`
- Modify: `cpp-common/CMakeLists.txt`

- [ ] **Step 1: Write the header-only driver**

Create `cpp-common/bench_driver.hpp`:

```cpp
#ifndef CPP_COMMON_BENCH_DRIVER_HPP
#define CPP_COMMON_BENCH_DRIVER_HPP

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Shared argv parsing for cpp-* benchmark ports.
//
// Recognised flags:
//   -s small|default|large  — resolved via preset_fn(size) -> path
//   -i <path>               — raw input path (bypasses preset)
//   -o <path>               — output path (overrides default_output)
//   -n N                    — iteration count (N >= 1)
//   -t N                    — thread count (N >= 1); benchmark decides what it means
//   --alloc-stats           — enable T1 tracking and print T1+T3 summary at shutdown
//   -h, --help              — print usage, return 1
//
// Each benchmark is responsible for:
//   - defining its own preset_fn (maps size token to an input path)
//   - passing its default output path
//   - using args.threads if the benchmark is multi-threaded (biojava ignores it)
//   - calling track_allocs / print_alloc_stats / print_t1_t3_agreement itself

namespace bench {

struct Args {
    const char* input       = nullptr;
    const char* output      = nullptr;
    int         iterations  = 1;
    int         threads     = 1;
    bool        alloc_stats = false;
};

using PresetFn = const char* (*)(const char* size);

// Returns:
//   0 = success (args populated, args.input non-null)
//   1 = --help requested (caller should exit 0)
//   2 = parse error or missing -s/-i (usage printed to stderr; caller should exit 2)
inline int parse_args(int argc, char** argv, Args& args,
                      PresetFn preset_fn,
                      const char* default_output) {
    args.output = default_output;

    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-s") && i + 1 < argc) {
            const char* p = preset_fn(argv[++i]);
            if (!p) { std::fprintf(stderr, "bad size: %s\n", argv[i]); return 2; }
            args.input = p;
        } else if (!std::strcmp(argv[i], "-i") && i + 1 < argc) {
            args.input = argv[++i];
        } else if (!std::strcmp(argv[i], "-o") && i + 1 < argc) {
            args.output = argv[++i];
        } else if (!std::strcmp(argv[i], "-n") && i + 1 < argc) {
            args.iterations = std::atoi(argv[++i]);
            if (args.iterations < 1) args.iterations = 1;
        } else if (!std::strcmp(argv[i], "-t") && i + 1 < argc) {
            args.threads = std::atoi(argv[++i]);
            if (args.threads < 1) args.threads = 1;
        } else if (!std::strcmp(argv[i], "--alloc-stats")) {
            args.alloc_stats = true;
        } else if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) {
            std::fprintf(stderr,
                "Usage: %s (-s small|default|large | -i <path>) "
                "[-o <out>] [-n N] [-t N] [--alloc-stats]\n", argv[0]);
            return 1;
        } else {
            std::fprintf(stderr, "unknown arg: %s\n", argv[i]);
            std::fprintf(stderr,
                "Usage: %s (-s small|default|large | -i <path>) "
                "[-o <out>] [-n N] [-t N] [--alloc-stats]\n", argv[0]);
            return 2;
        }
    }
    if (!args.input) {
        std::fprintf(stderr,
            "Usage: %s (-s small|default|large | -i <path>) "
            "[-o <out>] [-n N] [-t N] [--alloc-stats]\n", argv[0]);
        return 2;
    }
    return 0;
}

}  // namespace bench
#endif
```

- [ ] **Step 2: Write the unit test**

Create `cpp-common/test_bench_driver_main.cpp`:

```cpp
#include "bench_driver.hpp"
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

static const char* preset(const char* size) {
    if (!std::strcmp(size, "small"))   return "/tmp/small.in";
    if (!std::strcmp(size, "default")) return "/tmp/default.in";
    if (!std::strcmp(size, "large"))   return "/tmp/large.in";
    return nullptr;
}

int main() {
    // Case 1: -s small sets input via preset.
    {
        const char* argv[] = {"prog", "-s", "small"};
        bench::Args a;
        int rc = bench::parse_args(3, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 0);
        CHECK(a.input != nullptr);
        CHECK(!std::strcmp(a.input, "/tmp/small.in"));
        CHECK(!std::strcmp(a.output, "default.out"));
        CHECK(a.iterations == 1);
        CHECK(a.threads == 1);
        CHECK(a.alloc_stats == false);
    }

    // Case 2: -i overrides, -o overrides, -n sets iterations, -t sets threads, --alloc-stats toggles.
    {
        const char* argv[] = {"prog", "-i", "custom.in", "-o", "custom.out",
                              "-n", "3", "-t", "4", "--alloc-stats"};
        bench::Args a;
        int rc = bench::parse_args(10, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 0);
        CHECK(!std::strcmp(a.input, "custom.in"));
        CHECK(!std::strcmp(a.output, "custom.out"));
        CHECK(a.iterations == 3);
        CHECK(a.threads == 4);
        CHECK(a.alloc_stats == true);
    }

    // Case 3: missing -s/-i returns 2.
    {
        const char* argv[] = {"prog"};
        bench::Args a;
        int rc = bench::parse_args(1, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 2);
    }

    // Case 4: bad size returns 2.
    {
        const char* argv[] = {"prog", "-s", "tiny"};
        bench::Args a;
        int rc = bench::parse_args(3, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 2);
    }

    // Case 5: --help returns 1.
    {
        const char* argv[] = {"prog", "--help"};
        bench::Args a;
        int rc = bench::parse_args(2, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 1);
    }

    // Case 6: unknown arg returns 2.
    {
        const char* argv[] = {"prog", "-s", "small", "--weird"};
        bench::Args a;
        int rc = bench::parse_args(4, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 2);
    }

    // Case 7: iterations and threads clamped to >=1.
    {
        const char* argv[] = {"prog", "-s", "small", "-n", "0", "-t", "-5"};
        bench::Args a;
        int rc = bench::parse_args(7, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 0);
        CHECK(a.iterations == 1);
        CHECK(a.threads == 1);
    }

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 3: Add the test target to `cpp-common/CMakeLists.txt`**

Append:

```cmake
# bench_driver is header-only, so there is no library target. The header
# is accessible via cpp_common_alloc_track's PUBLIC include dir (same
# directory), so any consumer that links either cpp_common_* library gets
# the header path for free.

add_executable(cpp_common_test_bench_driver test_bench_driver_main.cpp)
target_include_directories(cpp_common_test_bench_driver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_test_bench_driver PRIVATE ${CPP_COMMON_WARNINGS})
add_test(NAME cpp_common_bench_driver COMMAND cpp_common_test_bench_driver)
set_tests_properties(cpp_common_bench_driver PROPERTIES LABELS "unit")
```

- [ ] **Step 4: Build and run**

```bash
cmake --build build -j
cd build && ctest -R cpp_common_bench_driver --output-on-failure
cd ..
```

Expected: test passes, `OK` on stderr.

- [ ] **Step 5: Commit**

```bash
git add cpp-common/bench_driver.hpp cpp-common/test_bench_driver_main.cpp \
        cpp-common/CMakeLists.txt
git commit -m "cpp-common: header-only bench_driver for -s/-i/-o/-n/-t/--alloc-stats"
```

---

## Task 5: Migrate `cpp-biojava/a1` to cpp-common

**Files:**
- Modify: `cpp-biojava/a1/CMakeLists.txt`
- Modify: `cpp-biojava/a1/main.cpp`

- [ ] **Step 1: Switch `a1_configure` to link cpp-common libraries**

In `cpp-biojava/a1/CMakeLists.txt`, find this function (line 16):

```cmake
function(a1_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE cpp_biojava_alloc_track m)
  target_compile_options(${TARGET} PRIVATE ${CPP_BIOJAVA_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()
```

Change to:

```cmake
function(a1_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
  target_compile_options(${TARGET} PRIVATE ${CPP_BIOJAVA_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()
```

Also adjust the `add_allocator_variants` call on line 35 so the allocator-variant binaries link the cpp-common libs instead of the old `cpp_biojava_alloc_track`:

```cmake
add_allocator_variants(biojava_a1 SRCS ${A1_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check m)
```

- [ ] **Step 2: Swap `main.cpp` to `bench::parse_args`**

In `cpp-biojava/a1/main.cpp`, change the top includes to add the two new headers:

```cpp
#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include "fasta.hpp"
#include "formatter.hpp"
#include "properties.hpp"
#include <cstdio>
```

Remove the `#include <cstdlib>` and `#include <cstring>` lines (they are no longer needed; `bench_driver.hpp` pulls them in transitively where used).

Replace the `usage(...)` function (lines 16–21) — delete it entirely.

Replace the `main` function body (lines 23–72) with:

```cpp
int main(int argc, char** argv) {
    bench::Args args;
    int rc = bench::parse_args(argc, argv, args, preset_to_path, "scratch/biojava.out");
    if (rc != 0) return rc;  // 1 = --help, 2 = parse error

    track_allocs = args.alloc_stats ? 1 : 0;

    for (int iter = 0; iter < args.iterations; iter++) {
        std::FILE* out = std::fopen(args.output, "w");
        if (!out) { std::perror(args.output); return 1; }
        format_csv_header(out);

        auto reader = FastaReader::open(args.input);
        if (!reader) { std::perror(args.input); return 1; }

        PropertyRow row;
        int n = 0;
        while (auto seq = reader->next_sequence()) {
            n++;
            row.name = seq->name;
            compute_all(seq, row);
            format_csv_row(row, out);
            format_progress(n, stdout);
        }
        std::fputc('\n', stdout);
        std::fclose(out);
    }

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

Keep the existing `preset_to_path` function above `main` unchanged.

- [ ] **Step 3: Build a1 and run its unit tests**

```bash
cmake --build build -j
cd build && ctest -R cpp_biojava_a1 --output-on-failure
cd ..
```

Expected: `cpp_biojava_a1_fasta`, `cpp_biojava_a1_properties`, `cpp_biojava_a1_formatter` all pass.

- [ ] **Step 4: Run the byte-identical equivalence test**

```bash
(cd cpp-biojava/a1 && pytest -q test_biojava_a1_equivalence.py)
```

Expected: all three sizes (small, default, large) report byte-identical CSV vs the Java reference.

- [ ] **Step 5: Smoke-test `--alloc-stats` output**

```bash
./cpp-biojava/a1/biojava_a1 -s small --alloc-stats 2>&1 | grep -E "alloc_count|T1=|mallinfo"
```

Expected (Linux): both `alloc_count=N alloc_bytes=M …` and `T1=... T3=... drift=...` lines appear. Expected (macOS): `T3 unavailable; skipping agreement check` instead of the drift line.

- [ ] **Step 6: Commit**

```bash
git add cpp-biojava/a1/CMakeLists.txt cpp-biojava/a1/main.cpp
git commit -m "cpp-biojava/a1: migrate to cpp-common (alloc_track, mallinfo_check, bench_driver)"
```

---

## Task 6: Migrate `cpp-biojava/a3` to cpp-common

**Files:**
- Modify: `cpp-biojava/a3/CMakeLists.txt`
- Modify: `cpp-biojava/a3/Main.cpp`

- [ ] **Step 1: Switch `a3_configure` and allocator-variant link line**

In `cpp-biojava/a3/CMakeLists.txt` line 20:

```cmake
function(a3_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
  target_compile_options(${TARGET} PRIVATE ${CPP_BIOJAVA_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()
```

And line 38:

```cmake
add_allocator_variants(biojava_a3 SRCS ${A3_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check m)
```

- [ ] **Step 2: Swap `Main.cpp` to `bench::parse_args`**

In `cpp-biojava/a3/Main.cpp`, top includes:

```cpp
#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include "FastaReader.hpp"
#include "Formatter.hpp"
#include "PeptidePropertiesImpl.hpp"
#include <cstdio>
#include <memory>
```

Remove `#include <cstdlib>` and `#include <cstring>`.

Delete the `usage(...)` function (lines 17–20).

Replace `main` body (lines 22–71) with:

```cpp
int main(int argc, char** argv) {
    bench::Args args;
    int rc = bench::parse_args(argc, argv, args, preset_to_path, "scratch/biojava.out");
    if (rc != 0) return rc;

    track_allocs = args.alloc_stats ? 1 : 0;

    // A3: props held through the interface, not the impl.
    std::shared_ptr<IPeptideProperties> props = std::make_shared<PeptidePropertiesImpl>();

    for (int iter = 0; iter < args.iterations; iter++) {
        std::FILE* out = std::fopen(args.output, "w");
        if (!out) { std::perror(args.output); return 1; }
        format_csv_header(out);

        auto reader = FastaReader::open(args.input);
        if (!reader) { std::perror(args.input); return 1; }

        int n = 0;
        while (auto seq = reader->nextSequence()) {
            n++;
            format_csv_row(seq->header(), *props, seq, out);
            format_progress(n, stdout);
        }
        std::fputc('\n', stdout);
        std::fclose(out);
    }

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

Keep `preset_to_path` unchanged.

- [ ] **Step 3: Update the compound-interning test's link**

In `cpp-biojava/a3/CMakeLists.txt` at the bottom, the test already uses `a3_configure`, so it inherits the new link list automatically — no further edit needed. Just confirm by re-reading the block (lines 48–56).

- [ ] **Step 4: Build a3 and run its unit test**

```bash
cmake --build build -j
cd build && ctest -R cpp_biojava_a3 --output-on-failure
cd ..
```

Expected: `cpp_biojava_a3_compound_interning` passes.

- [ ] **Step 5: Run the byte-identical equivalence test**

```bash
(cd cpp-biojava/a3 && pytest -q test_biojava_a3_equivalence.py)
```

Expected: all three sizes report byte-identical CSV vs the Java reference.

- [ ] **Step 6: Smoke-test `--alloc-stats`**

```bash
./cpp-biojava/a3/biojava_a3 -s small --alloc-stats 2>&1 | grep -E "alloc_count|T1=|mallinfo"
```

Expected: same as Task 5 Step 5.

- [ ] **Step 7: Commit**

```bash
git add cpp-biojava/a3/CMakeLists.txt cpp-biojava/a3/Main.cpp
git commit -m "cpp-biojava/a3: migrate to cpp-common (alloc_track, mallinfo_check, bench_driver)"
```

---

## Task 7: Delete obsolete `cpp-biojava/alloc_track*` and its test

**Files:**
- Delete: `cpp-biojava/alloc_track.hpp`
- Delete: `cpp-biojava/alloc_track.cpp`
- Delete: `cpp-biojava/test_alloc_track_main.cpp`
- Modify: `cpp-biojava/CMakeLists.txt`

- [ ] **Step 1: Trim `cpp-biojava/CMakeLists.txt`**

Current content:

```cmake
# Shared C++17 flags for both A1 and A3
set(CPP_BIOJAVA_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Shared T1 allocation tracker used by both variants (and their tests)
add_library(cpp_biojava_alloc_track STATIC alloc_track.cpp)
target_include_directories(cpp_biojava_alloc_track PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_biojava_alloc_track PRIVATE ${CPP_BIOJAVA_WARNINGS})

add_executable(cpp_biojava_test_alloc_track test_alloc_track_main.cpp)
target_link_libraries(cpp_biojava_test_alloc_track PRIVATE cpp_biojava_alloc_track)
target_compile_options(cpp_biojava_test_alloc_track PRIVATE ${CPP_BIOJAVA_WARNINGS})
add_test(NAME cpp_biojava_alloc_track
         COMMAND cpp_biojava_test_alloc_track)
set_tests_properties(cpp_biojava_alloc_track PROPERTIES LABELS "unit")

add_subdirectory(a1)
add_subdirectory(a3)
```

Replace with:

```cmake
# Shared C++17 flags for both A1 and A3.
# (T1/T3 tracker + bench_driver are provided by cpp-common/.)
set(CPP_BIOJAVA_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

add_subdirectory(a1)
add_subdirectory(a3)
```

- [ ] **Step 2: Delete the obsolete files**

```bash
rm cpp-biojava/alloc_track.hpp \
   cpp-biojava/alloc_track.cpp \
   cpp-biojava/test_alloc_track_main.cpp
```

- [ ] **Step 3: Full clean rebuild to prove no stale links remain**

```bash
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Expected: build succeeds. No references to `cpp_biojava_alloc_track` anywhere.

- [ ] **Step 4: Run the full cpp-* test subset**

```bash
cd build && ctest -R 'cpp_(common|biojava)' --output-on-failure
cd ..
```

Expected: all 5 tests pass (3 cpp-common + 3 a1 + 1 a3 compound-interning = actually 7; let's be precise — `cpp_common_alloc_track`, `cpp_common_mallinfo_check`, `cpp_common_bench_driver`, `cpp_biojava_a1_fasta`, `cpp_biojava_a1_properties`, `cpp_biojava_a1_formatter`, `cpp_biojava_a3_compound_interning` = 7).

- [ ] **Step 5: Commit**

```bash
git add -A cpp-biojava
git commit -m "cpp-biojava: remove legacy alloc_track; tracker now lives in cpp-common"
```

---

## Task 8: Full pipeline validation

**Files:**
- No code changes — pure validation. Confirms the pilot's correctness and measurement gates still pass.

- [ ] **Step 1: Clean rebuild from scratch**

```bash
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2>&1 | tail -20
```

Expected: build completes. No warnings from cpp-common or cpp-biojava files. If `-Wold-style-cast` or `-Wnon-virtual-dtor` fires on any cpp-common file, fix the issue inline before continuing (these warnings will bite every future cpp-* port if tolerated now).

- [ ] **Step 2: Run the full ctest unit-test suite**

```bash
cd build && ctest -L unit --output-on-failure
cd ..
```

Expected: all unit tests pass. Note the `cpp_biojava_alloc_track` test (old name) is gone; `cpp_common_alloc_track` replaces it.

- [ ] **Step 3: Run the byte-identical equivalence tests (pilot correctness gate)**

```bash
(cd cpp-biojava/a1 && pytest -q test_biojava_a1_equivalence.py)
(cd cpp-biojava/a3 && pytest -q test_biojava_a3_equivalence.py)
```

Expected: both pytest runs pass all three sizes (small / default / large) for both A1 and A3. This is the pilot's hard gate — if it fails here, the extraction broke something and must be fixed before merging.

- [ ] **Step 4: Measurement smoke test — alloc counters survive the refactor**

```bash
./cpp-biojava/a1/biojava_a1 -s small --alloc-stats 2> /tmp/a1.stats
./cpp-biojava/a3/biojava_a3 -s small --alloc-stats 2> /tmp/a3.stats

grep -E "alloc_count|T1=" /tmp/a1.stats /tmp/a3.stats
```

Expected (Linux):
- `a1.stats` contains `alloc_count=~1703` and `T1=... T3=... drift=...%` (drift under 20%).
- `a3.stats` contains `alloc_count=~7690` (A3 allocates ~4.5× more than A1 — confirmed preliminary macOS number). Drift under 20%.

Expected (macOS): same `alloc_count` lines; the `T1=...` drift line is replaced by `T3 unavailable; skipping agreement check`.

If counts differ materially from the pilot's preliminary numbers (A1 ~1.7K, A3 ~7.7K at small), investigate — something in the refactor changed what gets allocated. Most likely suspect: `bench_driver.hpp` causing an unexpected `std::string` spill or a cstdlib pull-in that itself allocates.

- [ ] **Step 5: Run the pilot sweep script's correctness-gate-only section**

```bash
# From benchmarks/
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd c-biojava && make setup-data)
ln -sfn ../../c-biojava/data cpp-biojava/a1/data
ln -sfn ../../c-biojava/data cpp-biojava/a3/data
mkdir -p cpp-biojava/a1/scratch cpp-biojava/a3/scratch
(cd cpp-biojava/a1 && pytest -q test_biojava_a1_equivalence.py)
(cd cpp-biojava/a3 && pytest -q test_biojava_a3_equivalence.py)
```

Expected: identical to Step 3 — passes. This confirms `run_pilot_sweep.sh` still works end-to-end through the "correctness gate" phase (which is all this plan needs to validate; the actual 5-trial Linux sweep is outside this plan's scope).

- [ ] **Step 6: Final commit (if any validation required a fix)**

If Steps 1–5 required any fix (e.g. a warning to silence or a count mismatch to chase), commit each fix with a descriptive message. Otherwise no final commit is needed — the work is already on the branch from Tasks 1–7.

```bash
git status  # should be clean
git log --oneline -10  # should show 7 commits from Tasks 1–7
```

---

## Self-review — spec coverage

- **Spec §9 "Day-1 extraction from cpp-biojava":** covered by Tasks 2–4 (T1, T3, bench_driver).
- **Spec §10 "Allocation tracking (T1 + T3)":** T1 and T3 interfaces preserved exactly; Task 8 Step 4 confirms counters still work.
- **Spec §5 "Repository layout — cpp-common/":** Tasks 1, 2, 3, 4 create the four files the spec calls out.
- **Spec §13 "Validation":** Task 8 runs byte-identical equivalence, T1/T3 agreement, and ctest unit suite — the three validation axes.
- **Spec §14 "Sequencing" step 1:** this plan is exactly that step; its completion unblocks step 2 (cpp-sunflow).
- **Spec §9 "Env var unified: `BENCH_CPP_TRACK_ALLOCS`":** **Not in this plan.** The pilot code does not currently honour any such env var; `track_allocs` is set directly from `--alloc-stats`. Leaving the unification for a follow-up so this extraction stays a pure refactor. Add to the cpp-sunflow plan or a dedicated env-var plan.

## Open items intentionally deferred

- **`BENCH_CPP_TRACK_ALLOCS` env var support** — spec §9, deferred as above.
- **`cpp-common/java_compat/`** — spec §9, grows lazily; not created here.
- **`cpp-common/lucene/`** — spec §8.2, created during Lucene tier; not here.
- **New benchmark ports (cpp-sunflow, cpp-graphchi, cpp-xalan, cpp-h2, cpp-luindex, cpp-lusearch)** — separate per-benchmark plans.
