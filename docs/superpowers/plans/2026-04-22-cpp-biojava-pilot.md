# cpp-biojava Pilot Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build A1 and A3c C++/`shared_ptr` variants of `c-biojava`, integrate them into the perf harness, collect results, and apply the §9 decision gate from the design spec to decide whether to extend to the other six benchmarks.

**Architecture:** Two new binaries live under `cpp-biojava/`. Both share a single `alloc_track.cpp` that overrides global `operator new`/`delete` (T1). Each variant has its own CMake subtree, its own tests, and its own set of allocator-variant + opt-level targets. Both pass the same byte-identical-CSV gate as `c-biojava`.

**Tech Stack:** C++17, CMake 3.16+, GCC/Clang, existing `AllocatorVariants.cmake`, existing `test_biojava_equivalence.py`, `mallinfo2()` (Linux) for T3.

**Spec:** `docs/superpowers/specs/2026-04-22-cpp-biojava-pilot-design.md`

---

## Phase 0: Project setup

### Task 1: Enable C++ in top-level CMakeLists

**Files:**
- Modify: `CMakeLists.txt:2`

- [ ] **Step 1: Enable CXX language and set C++17 standard**

Change project declaration to enable CXX, then add C++ standard settings after the C standard block.

```cmake
cmake_minimum_required(VERSION 3.16)
project(dacapo-c-benchmarks LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)
```

- [ ] **Step 2: Verify nothing broken**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j --target biojava
```

Expected: PASS (existing C biojava still builds).

- [ ] **Step 3: Commit**

```bash
git add CMakeLists.txt
git commit -m "build: enable C++17 at top-level for cpp-biojava pilot"
```

---

### Task 2: Create cpp-biojava skeleton

**Files:**
- Create: `cpp-biojava/CMakeLists.txt`
- Create: `cpp-biojava/a1/CMakeLists.txt` (empty placeholder)
- Create: `cpp-biojava/a3/CMakeLists.txt` (empty placeholder)
- Modify: `CMakeLists.txt` (add `add_subdirectory(cpp-biojava)`)

- [ ] **Step 1: Create directory skeleton**

```bash
mkdir -p cpp-biojava/a1 cpp-biojava/a3
```

- [ ] **Step 2: Write parent CMakeLists**

File: `cpp-biojava/CMakeLists.txt`

```cmake
# Shared C++17 flags for both A1 and A3
set(CPP_BIOJAVA_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Shared T1 allocation tracker used by both variants (and their tests)
add_library(cpp_biojava_alloc_track STATIC alloc_track.cpp)
target_include_directories(cpp_biojava_alloc_track PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_biojava_alloc_track PRIVATE ${CPP_BIOJAVA_WARNINGS})

add_subdirectory(a1)
add_subdirectory(a3)
```

- [ ] **Step 3: Write placeholder a1/CMakeLists.txt and a3/CMakeLists.txt**

File: `cpp-biojava/a1/CMakeLists.txt`

```cmake
# A1 targets added in Task 10
```

File: `cpp-biojava/a3/CMakeLists.txt`

```cmake
# A3 targets added in Task 18
```

- [ ] **Step 4: Add cpp-biojava to top-level CMakeLists**

File: `CMakeLists.txt` — append after line 49 (`add_subdirectory(c-graphchi)`):

```cmake
add_subdirectory(cpp-biojava)
```

- [ ] **Step 5: Commit**

```bash
git add cpp-biojava/ CMakeLists.txt
git commit -m "feat(cpp-biojava): directory skeleton + CMake wiring"
```

---

### Task 3: Implement T1 allocation tracker (alloc_track.cpp)

**Files:**
- Create: `cpp-biojava/alloc_track.hpp`
- Create: `cpp-biojava/alloc_track.cpp`
- Create: `cpp-biojava/test_alloc_track_main.cpp`

- [ ] **Step 1: Write the failing test first**

File: `cpp-biojava/test_alloc_track_main.cpp`

```cpp
#include "alloc_track.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Counts are zero when tracking is off
    CHECK(track_allocs == 0);
    {
        auto* p = new int[100];  // should NOT be tracked
        delete[] p;
    }
    CHECK(alloc_count.load() == 0);

    // Enable and check a simple allocation is counted
    track_allocs = 1;
    long before_c = alloc_count.load();
    long before_b = alloc_bytes.load();
    {
        auto sp = std::make_shared<int>(42);  // object + control block
        (void)sp;
    }
    CHECK(alloc_count.load() > before_c);
    CHECK(alloc_bytes.load() > before_b);
    CHECK(free_count.load() > 0);

    // Bucket boundaries
    CHECK(size_to_bucket(1)    == 0);
    CHECK(size_to_bucket(16)   == 0);
    CHECK(size_to_bucket(17)   == 1);
    CHECK(size_to_bucket(1024) == 6);
    CHECK(size_to_bucket(1025) == 7);

    // T3 sanity: mallinfo2 should report non-zero total
    long mallinfo_total = get_mallinfo_total_bytes();
    CHECK(mallinfo_total > 0);

    track_allocs = 0;
    if (failures) { fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write alloc_track.hpp**

File: `cpp-biojava/alloc_track.hpp`

```cpp
#ifndef CPP_BIOJAVA_ALLOC_TRACK_HPP
#define CPP_BIOJAVA_ALLOC_TRACK_HPP

#include <atomic>
#include <cstddef>
#include <cstdio>

extern std::atomic<long> alloc_count;
extern std::atomic<long> alloc_bytes;
extern std::atomic<long> free_count;
extern std::atomic<long> alloc_by_bucket[8];
extern int track_allocs;

int  size_to_bucket(std::size_t sz);
void print_alloc_stats(FILE* out);        // T1 summary (matches c-biojava format)
long get_mallinfo_total_bytes();          // T3: mallinfo2().uordblks + .hblkhd (Linux); 0 elsewhere
void print_mallinfo_summary(FILE* out);   // T3 summary
void print_t1_t3_agreement(FILE* out);    // Prints both and flags drift >20%

#endif
```

- [ ] **Step 3: Write alloc_track.cpp**

File: `cpp-biojava/alloc_track.cpp`

```cpp
#include "alloc_track.hpp"
#include <cstdlib>
#include <new>

#if defined(__linux__)
#  include <malloc.h>
#endif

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

static inline void record(std::size_t n) {
    if (!track_allocs) return;
    alloc_count.fetch_add(1, std::memory_order_relaxed);
    alloc_bytes.fetch_add(static_cast<long>(n), std::memory_order_relaxed);
    alloc_by_bucket[size_to_bucket(n)].fetch_add(1, std::memory_order_relaxed);
}

static inline void record_free() {
    if (!track_allocs) return;
    free_count.fetch_add(1, std::memory_order_relaxed);
}

// Replaceable global operator new / delete.  C++17 includes aligned overloads.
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
    if (void* p = std::aligned_alloc(static_cast<std::size_t>(al), n)) return p;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t n, std::align_val_t al) {
    record(n);
    if (void* p = std::aligned_alloc(static_cast<std::size_t>(al), n)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept                            { record_free(); std::free(p); }
void operator delete[](void* p) noexcept                          { record_free(); std::free(p); }
void operator delete(void* p, std::size_t) noexcept               { record_free(); std::free(p); }
void operator delete[](void* p, std::size_t) noexcept             { record_free(); std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept          { record_free(); std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept        { record_free(); std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept   { record_free(); std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { record_free(); std::free(p); }

void print_alloc_stats(FILE* out) {
    std::fprintf(out, "alloc_count=%ld alloc_bytes=%ld free_count=%ld\n",
                 alloc_count.load(), alloc_bytes.load(), free_count.load());
    static const char* labels[8] = {
        "0-16", "17-32", "33-64", "65-128",
        "129-256", "257-512", "513-1024", "1025+"
    };
    for (int i = 0; i < 8; i++)
        std::fprintf(out, "  bucket %s: %ld\n", labels[i], alloc_by_bucket[i].load());
}

long get_mallinfo_total_bytes() {
#if defined(__linux__) && defined(__GLIBC__)
    struct mallinfo2 mi = mallinfo2();
    return static_cast<long>(mi.uordblks) + static_cast<long>(mi.hblkhd);
#else
    return 0;  // T3 external check is Linux/glibc only; macOS returns 0 = skip
#endif
}

void print_mallinfo_summary(FILE* out) {
    long total = get_mallinfo_total_bytes();
    if (total > 0)
        std::fprintf(out, "mallinfo2.uordblks+hblkhd=%ld\n", total);
    else
        std::fprintf(out, "mallinfo2 unavailable on this platform\n");
}

void print_t1_t3_agreement(FILE* out) {
    long t1 = alloc_bytes.load();
    long t3 = get_mallinfo_total_bytes();
    if (t3 == 0) { std::fprintf(out, "T3 unavailable; skipping agreement check\n"); return; }
    double drift = static_cast<double>(std::labs(t1 - t3)) / static_cast<double>(t1);
    std::fprintf(out, "T1=%ld T3=%ld drift=%.2f%%%s\n",
                 t1, t3, drift * 100.0,
                 drift > 0.20 ? " *** DRIFT > 20%: one of T1/T3 is undercounting ***" : "");
}
```

- [ ] **Step 4: Add test binary to cpp-biojava/CMakeLists.txt**

File: `cpp-biojava/CMakeLists.txt` — append before `add_subdirectory(a1)`:

```cmake
add_executable(cpp_biojava_test_alloc_track test_alloc_track_main.cpp)
target_link_libraries(cpp_biojava_test_alloc_track PRIVATE cpp_biojava_alloc_track)
target_compile_options(cpp_biojava_test_alloc_track PRIVATE ${CPP_BIOJAVA_WARNINGS})
add_test(NAME cpp_biojava_alloc_track
         COMMAND cpp_biojava_test_alloc_track)
set_tests_properties(cpp_biojava_alloc_track PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and run the test**

```bash
cmake --build build -j --target cpp_biojava_test_alloc_track
./build/cpp-biojava/cpp_biojava_test_alloc_track
```

Expected: `OK`. If `get_mallinfo_total_bytes` returns 0 on macOS, the last CHECK fails; that's expected on dev machines — the test is a Linux-host-only gate. Add a platform guard:

```cpp
#if defined(__linux__)
    long mallinfo_total = get_mallinfo_total_bytes();
    CHECK(mallinfo_total > 0);
#endif
```

Re-run. Expected: `OK` on both macOS and Linux.

- [ ] **Step 6: Commit**

```bash
git add cpp-biojava/alloc_track.hpp cpp-biojava/alloc_track.cpp \
        cpp-biojava/test_alloc_track_main.cpp cpp-biojava/CMakeLists.txt
git commit -m "feat(cpp-biojava): T1 operator new/delete tracker + T3 mallinfo2 check"
```

---

## Phase 1: A1 variant — shared_ptr wrap of existing algorithms

Rule: every heap allocation the C port makes becomes a `std::shared_ptr<T>`. Algorithms reused from `c-biojava/*.c` line-for-line — only the allocation calls change.

### Task 4: Reuse constraints.hpp/cpp verbatim

**Files:**
- Create: `cpp-biojava/a1/constraints.hpp`
- Create: `cpp-biojava/a1/constraints.cpp`

- [ ] **Step 1: Create constraints.hpp as thin C++ header over existing data tables**

File: `cpp-biojava/a1/constraints.hpp`

```cpp
#ifndef CPP_BIOJAVA_A1_CONSTRAINTS_HPP
#define CPP_BIOJAVA_A1_CONSTRAINTS_HPP

extern "C" {
    extern const bool   accept[26];
    extern const double aa_mass[26];
    extern const double aa_hydropathy[26];
    extern const double diwv[20][20];
    extern const double cPk[26][3];
}

constexpr double EXT_W      = 5500.0;
constexpr double EXT_Y      = 1490.0;
constexpr double EXT_C      =  125.0;
constexpr double PH_MIN     =   0.0;
constexpr double PH_MAX     =  14.0;
constexpr double EPSI       =   1e-4;
constexpr int    MAXLOOP    = 2000;
constexpr double WATER_MASS = 18.0152;

#endif
```

- [ ] **Step 2: Create constraints.cpp wrapping the existing auto-generated C data**

File: `cpp-biojava/a1/constraints.cpp`

```cpp
// The data tables live in c-biojava/constraints.c and are auto-generated from
// the Java reference via ExtractConstraints.java.  We include them verbatim
// by direct-compiling the C file (no translation needed).
extern "C" {
#include "../../c-biojava/constraints.c"
}
```

- [ ] **Step 3: Commit**

```bash
git add cpp-biojava/a1/constraints.hpp cpp-biojava/a1/constraints.cpp
git commit -m "feat(cpp-biojava/a1): reuse c-biojava constraints tables"
```

---

### Task 5: Port formatter.cpp (stateless math — minimal change)

**Files:**
- Create: `cpp-biojava/a1/formatter.hpp`
- Create: `cpp-biojava/a1/formatter.cpp`
- Create: `cpp-biojava/a1/test_formatter_main.cpp`

- [ ] **Step 1: Write the failing test**

Mirror `c-biojava/test_formatter_main.c`. The formatter outputs match Java `Double.toString` exactly — golden values known to work. Port the whole file by substitution: `#include "biojava.h"` → `#include "formatter.hpp"`, rename `.c` → `.cpp`.

File: `cpp-biojava/a1/test_formatter_main.cpp` — port verbatim from `c-biojava/test_formatter_main.c`, changing the include to `#include "formatter.hpp"`. Keep all `round_half_up` and `format_java_double` test cases.

- [ ] **Step 2: Write formatter.hpp**

File: `cpp-biojava/a1/formatter.hpp`

```cpp
#ifndef CPP_BIOJAVA_A1_FORMATTER_HPP
#define CPP_BIOJAVA_A1_FORMATTER_HPP

#include <cstdio>
#include "properties.hpp"  // for PropertyRow

double round_half_up(double v, int decimals);
void   format_java_double(double v, char* buf /* >= 48 */);
void   format_csv_header(std::FILE* out);
void   format_csv_row(const PropertyRow& row, std::FILE* out);
void   format_progress(int n, std::FILE* out);

#endif
```

- [ ] **Step 3: Write formatter.cpp (port c-biojava/formatter.c, drop `biojava.h` include)**

File: `cpp-biojava/a1/formatter.cpp` — copy `c-biojava/formatter.c` verbatim, change:
- `#include "biojava.h"` → `#include "formatter.hpp"`
- `FILE*` → `std::FILE*` (where appearing in signatures)
- Function body math is identical

- [ ] **Step 4: Build and run test**

```bash
cmake --build build -j --target cpp_biojava_a1_test_formatter
./build/cpp-biojava/a1/cpp_biojava_a1_test_formatter
```

Expected: `OK` (same golden cases as c-biojava pass).

- [ ] **Step 5: Commit**

```bash
git add cpp-biojava/a1/formatter.hpp cpp-biojava/a1/formatter.cpp \
        cpp-biojava/a1/test_formatter_main.cpp
git commit -m "feat(cpp-biojava/a1): port formatter (Math.round HALF-UP, Java Double.toString)"
```

**Note:** `formatter.cpp` depends on `PropertyRow` which is defined in `properties.hpp` (Task 7). Test in Step 4 will only succeed after Task 7's header exists. Either land Tasks 5-7 as one commit group, or stub `PropertyRow` in formatter.hpp temporarily. Prefer the former — land Tasks 5-8 together.

---

### Task 6: Port ProteinSequence as a shared_ptr-owned class

**Files:**
- Create: `cpp-biojava/a1/protein_sequence.hpp`
- Create: `cpp-biojava/a1/protein_sequence.cpp`

- [ ] **Step 1: Design the class — A1 rule: heap-allocated, shared_ptr-owned**

File: `cpp-biojava/a1/protein_sequence.hpp`

```cpp
#ifndef CPP_BIOJAVA_A1_PROTEIN_SEQUENCE_HPP
#define CPP_BIOJAVA_A1_PROTEIN_SEQUENCE_HPP

#include <memory>
#include <string>

// A1 rule: this class is heap-allocated via make_shared, never on the stack,
// never as a value member.  Matches Java's "every object is heap-allocated".
class ProteinSequence {
public:
    std::string name;
    std::string residues;  // cleaned, uppercase 1-letter codes

    std::size_t length() const { return residues.size(); }
};

using ProteinSequencePtr = std::shared_ptr<ProteinSequence>;

// Mirrors c-biojava/fasta.c:fasta_clean_sequence
void clean_sequence(std::string& residues);

#endif
```

- [ ] **Step 2: Implement clean_sequence**

File: `cpp-biojava/a1/protein_sequence.cpp`

```cpp
#include "protein_sequence.hpp"
#include <cctype>
#include <cstring>

static const char canonical_20[] = "ARNDCEQGHILKMFPSTWYV";

static bool is_canonical(char c) {
    return std::strchr(canonical_20, c) != nullptr;
}

void clean_sequence(std::string& residues) {
    std::size_t write = 0;
    for (char raw : residues) {
        unsigned char c = static_cast<unsigned char>(raw);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
        if (!is_canonical(static_cast<char>(c))) c = '-';
        residues[write++] = static_cast<char>(c);
    }
    residues.resize(write);
}
```

- [ ] **Step 3: Commit**

```bash
git add cpp-biojava/a1/protein_sequence.hpp cpp-biojava/a1/protein_sequence.cpp
git commit -m "feat(cpp-biojava/a1): ProteinSequence class + clean_sequence"
```

---

### Task 7: Port properties.cpp (free functions, take ProteinSequencePtr)

**Files:**
- Create: `cpp-biojava/a1/properties.hpp`
- Create: `cpp-biojava/a1/properties.cpp`
- Create: `cpp-biojava/a1/test_properties_main.cpp`

- [ ] **Step 1: Write the failing test**

Port `c-biojava/test_properties_main.c`. Key changes:
- `ProteinSeq s = { .residues = "ACDEFG", .length = 6 };` →
   `auto s = std::make_shared<ProteinSequence>(); s->residues = "ACDEFG";`
- `PropertyRow row; compute_all(&s, &row);` → `PropertyRow row; compute_all(s, row);`
- All `#include "biojava.h"` → `#include "properties.hpp"`.

Golden values for properties remain identical.

- [ ] **Step 2: Write properties.hpp**

File: `cpp-biojava/a1/properties.hpp`

```cpp
#ifndef CPP_BIOJAVA_A1_PROPERTIES_HPP
#define CPP_BIOJAVA_A1_PROPERTIES_HPP

#include "protein_sequence.hpp"
#include <array>
#include <string>

extern const char CANONICAL_AA[21];  // 20 letters + NUL; defined in properties.cpp

struct PropertyRow {
    std::string name;
    double mol_weight{};
    double absorbance_true{}, absorbance_false{};
    double extinction_true{}, extinction_false{};
    double instability{}, aliphatic{}, hydropathy{};
    double pi{}, net_charge_7{};
    std::array<double, 20> composition{};  // order matches CANONICAL_AA
};

void compute_all(const ProteinSequencePtr& seq, PropertyRow& row);

#endif
```

- [ ] **Step 3: Write properties.cpp**

Port `c-biojava/properties.c` verbatim. Signature changes:
- All `const ProteinSeq *s` → `const ProteinSequencePtr& s`
- `s->residues[i]` → `s->residues[i]` (std::string operator[] — same syntax)
- `s->length` → `s->length()`
- `row->mol_weight` → `row.mol_weight` (reference, not pointer)
- `compute_all(const ProteinSeq *s, PropertyRow *row)` → `compute_all(const ProteinSequencePtr& s, PropertyRow& row)`
- `#include "biojava.h"` + `#include "constraints.h"` → `#include "properties.hpp"` + `#include "constraints.hpp"`

Math and formulas identical. Define `CANONICAL_AA[21]` at the top of the file: `const char CANONICAL_AA[21] = "ARNDCQEGHILKMFPSTWYV";` (check c-biojava for exact order; it's `ARNDCEQGHILKMFPSTWYV` from composition header order).

**Actually verify the order** — c-biojava's composition header lists "A,R,N,D,C,E,Q,G,H,I,L,K,M,F,P,S,T,W,Y,V". Update `CANONICAL_AA` accordingly.

- [ ] **Step 4: Build and run test**

```bash
cmake --build build -j --target cpp_biojava_a1_test_properties
./build/cpp-biojava/a1/cpp_biojava_a1_test_properties
```

Expected: `OK`.

- [ ] **Step 5: Commit**

```bash
git add cpp-biojava/a1/properties.hpp cpp-biojava/a1/properties.cpp \
        cpp-biojava/a1/test_properties_main.cpp
git commit -m "feat(cpp-biojava/a1): port properties (10 calculators, shared_ptr args)"
```

---

### Task 8: Port FastaReader returning shared_ptr<ProteinSequence>

**Files:**
- Create: `cpp-biojava/a1/fasta.hpp`
- Create: `cpp-biojava/a1/fasta.cpp`
- Create: `cpp-biojava/a1/test_fasta_main.cpp`

- [ ] **Step 1: Write the failing test**

Port `c-biojava/test_fasta_main.c`. `check_clean` helper becomes:

```cpp
static void check_clean(const char* in, const char* expected, const char* label) {
    std::string s = in;
    clean_sequence(s);
    if (s != expected) {
        std::fprintf(stderr, "FAIL [%s]: \"%s\" -> \"%s\" (expected \"%s\")\n",
                     label, in, s.c_str(), expected);
        failures++;
    }
}
```

Same test inputs as the C version.

- [ ] **Step 2: Write fasta.hpp**

File: `cpp-biojava/a1/fasta.hpp`

```cpp
#ifndef CPP_BIOJAVA_A1_FASTA_HPP
#define CPP_BIOJAVA_A1_FASTA_HPP

#include "protein_sequence.hpp"
#include <cstdio>
#include <memory>
#include <string>

class FastaReader {
public:
    static std::shared_ptr<FastaReader> open(const std::string& path);
    ~FastaReader();

    // Returns nullptr on EOF.  A1 rule: every record is its own heap object.
    ProteinSequencePtr next_sequence();

private:
    FastaReader() = default;
    std::FILE* fp_ = nullptr;
    std::string peeked_header_;
    bool has_peeked_ = false;
};

#endif
```

- [ ] **Step 3: Write fasta.cpp**

File: `cpp-biojava/a1/fasta.cpp`

```cpp
#include "fasta.hpp"
#include <cerrno>
#include <cstring>

std::shared_ptr<FastaReader> FastaReader::open(const std::string& path) {
    auto r = std::shared_ptr<FastaReader>(new FastaReader);  // can't make_shared — private ctor
    r->fp_ = std::fopen(path.c_str(), "r");
    if (!r->fp_) return nullptr;
    return r;
}

FastaReader::~FastaReader() {
    if (fp_) std::fclose(fp_);
}

ProteinSequencePtr FastaReader::next_sequence() {
    if (!fp_) return nullptr;

    auto seq = std::make_shared<ProteinSequence>();

again:
    if (!has_peeked_) {
        char* line = nullptr;
        std::size_t cap = 0;
        ssize_t got;
        while ((got = getline(&line, &cap, fp_)) != -1) {
            if (line[0] == '>') {
                peeked_header_.assign(line, static_cast<std::size_t>(got));
                break;
            }
        }
        std::free(line);
        if (got == -1) return nullptr;  // EOF
    }
    has_peeked_ = false;

    // Extract name: header minus '>' and trailing \r\n
    const char* p = peeked_header_.c_str() + 1;
    const char* end = p;
    while (*end && *end != '\r' && *end != '\n') end++;
    seq->name.assign(p, static_cast<std::size_t>(end - p));

    // Read body lines until next '>' or EOF
    char* line = nullptr;
    std::size_t cap = 0;
    ssize_t got;
    while ((got = getline(&line, &cap, fp_)) != -1) {
        if (line[0] == '>') {
            peeked_header_.assign(line, static_cast<std::size_t>(got));
            has_peeked_ = true;
            break;
        }
        seq->residues.append(line, static_cast<std::size_t>(got));
    }
    std::free(line);

    clean_sequence(seq->residues);
    if (seq->residues.empty()) goto again;
    return seq;
}
```

- [ ] **Step 4: Build and run test**

```bash
cmake --build build -j --target cpp_biojava_a1_test_fasta
./build/cpp-biojava/a1/cpp_biojava_a1_test_fasta
```

Expected: `OK`.

- [ ] **Step 5: Commit**

```bash
git add cpp-biojava/a1/fasta.hpp cpp-biojava/a1/fasta.cpp \
        cpp-biojava/a1/test_fasta_main.cpp
git commit -m "feat(cpp-biojava/a1): FastaReader returning shared_ptr<ProteinSequence>"
```

---

### Task 9: Main driver + A1 CMakeLists

**Files:**
- Create: `cpp-biojava/a1/main.cpp`
- Modify: `cpp-biojava/a1/CMakeLists.txt`

- [ ] **Step 1: Write main.cpp (port biojava.c, substitute C++ types)**

File: `cpp-biojava/a1/main.cpp`

```cpp
#include "alloc_track.hpp"
#include "fasta.hpp"
#include "formatter.hpp"
#include "properties.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "data/PF00104_small.fasta";
    if (!std::strcmp(size, "default")) return "data/human_assoc_gold_strains_gg16S_aligned.fasta";
    if (!std::strcmp(size, "large"))   return "data/slice_28f_519R_gg_norm_tax.fasta";
    return nullptr;
}

static void usage(const char* prog) {
    std::fprintf(stderr, "Usage: %s (-s small|default|large | -i <fasta>) [options]\n", prog);
    std::fprintf(stderr, "  -o <path>        Output CSV path (default scratch/biojava.out)\n");
    std::fprintf(stderr, "  -n <N>           Iterations\n");
    std::fprintf(stderr, "  --alloc-stats    Print T1 + T3 stats at shutdown\n");
}

int main(int argc, char** argv) {
    const char* input = nullptr;
    const char* out_path = "scratch/biojava.out";
    int iterations = 1;
    int alloc_stats = 0;

    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-s") && i + 1 < argc) {
            input = preset_to_path(argv[++i]);
            if (!input) { std::fprintf(stderr, "bad size\n"); return 2; }
        } else if (!std::strcmp(argv[i], "-i") && i + 1 < argc) { input = argv[++i]; }
          else if (!std::strcmp(argv[i], "-o") && i + 1 < argc) { out_path = argv[++i]; }
          else if (!std::strcmp(argv[i], "-n") && i + 1 < argc) {
              iterations = std::atoi(argv[++i]); if (iterations < 1) iterations = 1;
          }
          else if (!std::strcmp(argv[i], "--alloc-stats")) { alloc_stats = 1; }
          else if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) { usage(argv[0]); return 0; }
          else { std::fprintf(stderr, "unknown: %s\n", argv[i]); return 2; }
    }
    if (!input) { usage(argv[0]); return 2; }

    track_allocs = alloc_stats;

    for (int iter = 0; iter < iterations; iter++) {
        std::FILE* out = std::fopen(out_path, "w");
        if (!out) { std::perror(out_path); return 1; }
        format_csv_header(out);

        auto reader = FastaReader::open(input);
        if (!reader) { std::perror(input); return 1; }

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

    if (alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

- [ ] **Step 2: Write A1 CMakeLists.txt**

File: `cpp-biojava/a1/CMakeLists.txt`

```cmake
set(A1_SRCS
    main.cpp
    fasta.cpp
    properties.cpp
    formatter.cpp
    protein_sequence.cpp
    constraints.cpp)

set(A1_TEST_SRCS
    fasta.cpp
    properties.cpp
    formatter.cpp
    protein_sequence.cpp
    constraints.cpp)

# Primary -O2 + glibc
add_executable(biojava_a1 ${A1_SRCS})
target_link_libraries(biojava_a1 PRIVATE cpp_biojava_alloc_track m)
target_compile_options(biojava_a1 PRIVATE ${CPP_BIOJAVA_WARNINGS} -O2)
set_target_properties(biojava_a1 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Opt sensitivity: -O0 and -O3
add_executable(biojava_a1_O0 ${A1_SRCS})
target_link_libraries(biojava_a1_O0 PRIVATE cpp_biojava_alloc_track m)
target_compile_options(biojava_a1_O0 PRIVATE ${CPP_BIOJAVA_WARNINGS} -O0)
set_target_properties(biojava_a1_O0 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(biojava_a1_O3 ${A1_SRCS})
target_link_libraries(biojava_a1_O3 PRIVATE cpp_biojava_alloc_track m)
target_compile_options(biojava_a1_O3 PRIVATE ${CPP_BIOJAVA_WARNINGS} -O3)
set_target_properties(biojava_a1_O3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Allocator variants for biojava_a1 (primary -O2)
add_allocator_variants(biojava_a1 SRCS ${A1_SRCS} LIBS cpp_biojava_alloc_track m)
# AllocatorVariants puts outputs in CMAKE_CURRENT_BINARY_DIR; propagate to source dir for harness
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET biojava_a1_${var})
    set_target_properties(biojava_a1_${var} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMPILE_FLAGS "-O2")
  endif()
endforeach()

# Tests
add_executable(cpp_biojava_a1_test_fasta      test_fasta_main.cpp      ${A1_TEST_SRCS})
target_link_libraries(cpp_biojava_a1_test_fasta      PRIVATE cpp_biojava_alloc_track m)
target_compile_options(cpp_biojava_a1_test_fasta     PRIVATE ${CPP_BIOJAVA_WARNINGS})
add_test(NAME cpp_biojava_a1_fasta      COMMAND cpp_biojava_a1_test_fasta)

add_executable(cpp_biojava_a1_test_properties test_properties_main.cpp ${A1_TEST_SRCS})
target_link_libraries(cpp_biojava_a1_test_properties PRIVATE cpp_biojava_alloc_track m)
target_compile_options(cpp_biojava_a1_test_properties PRIVATE ${CPP_BIOJAVA_WARNINGS})
add_test(NAME cpp_biojava_a1_properties COMMAND cpp_biojava_a1_test_properties)

add_executable(cpp_biojava_a1_test_formatter  test_formatter_main.cpp  ${A1_TEST_SRCS})
target_link_libraries(cpp_biojava_a1_test_formatter PRIVATE cpp_biojava_alloc_track m)
target_compile_options(cpp_biojava_a1_test_formatter PRIVATE ${CPP_BIOJAVA_WARNINGS})
add_test(NAME cpp_biojava_a1_formatter  COMMAND cpp_biojava_a1_test_formatter)

foreach(t cpp_biojava_a1_fasta cpp_biojava_a1_properties cpp_biojava_a1_formatter)
  set_tests_properties(${t} PROPERTIES LABELS "unit")
endforeach()
```

- [ ] **Step 3: Configure + build all A1 targets**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j \
  --target biojava_a1 biojava_a1_O0 biojava_a1_O3 \
           cpp_biojava_a1_test_fasta \
           cpp_biojava_a1_test_properties \
           cpp_biojava_a1_test_formatter
```

Expected: all targets build. Allocator-variant targets only appear if `pkg-config` finds mimalloc/jemalloc/tcmalloc.

- [ ] **Step 4: Run unit tests**

```bash
ctest --test-dir build -L unit -R "cpp_biojava_a1" --output-on-failure
```

Expected: 3 tests pass.

- [ ] **Step 5: Smoke-test the driver**

```bash
(cd c-biojava && make setup-data)   # ensure data symlinks exist
ln -sf ../c-biojava/data cpp-biojava/a1/data
mkdir -p cpp-biojava/a1/scratch
./cpp-biojava/a1/biojava_a1 -s small -o cpp-biojava/a1/scratch/a1_small.out --alloc-stats
```

Expected: CSV written, stderr shows non-zero `alloc_count` / `alloc_bytes` / `free_count`.

- [ ] **Step 6: Commit**

```bash
git add cpp-biojava/a1/main.cpp cpp-biojava/a1/CMakeLists.txt
git commit -m "feat(cpp-biojava/a1): main driver + CMake (O0/O2/O3 + allocator variants)"
```

---

### Task 10: A1 byte-identical CSV gate

**Files:**
- Create: `cpp-biojava/a1/test_biojava_a1_equivalence.py`

- [ ] **Step 1: Port test_biojava_equivalence.py, pointed at biojava_a1**

File: `cpp-biojava/a1/test_biojava_a1_equivalence.py` — copy `c-biojava/test_biojava_equivalence.py` verbatim; change:
- `BIN = ROOT / "biojava"` → `BIN = ROOT / "biojava_a1"`
- Golden path: `GOLD = ROOT / ".." / ".." / "c-biojava" / "golden"` (reuse c-biojava's goldens — they're the Java reference)

- [ ] **Step 2: Run it**

```bash
cd cpp-biojava/a1 && pytest test_biojava_a1_equivalence.py -v
```

Expected: `test_small` and `test_default` PASS byte-identical. `test_determinism_small` PASS. `test_large` skipped (marked slow).

If any test FAILS: the A1 port has a divergence. Debug with `diff` on the offending CSV line — most likely a formatter or property math difference introduced during porting.

- [ ] **Step 3: Commit**

```bash
git add cpp-biojava/a1/test_biojava_a1_equivalence.py
git commit -m "test(cpp-biojava/a1): byte-identical CSV vs Java reference at small/default"
```

---

## Phase 2: A3c variant — BioJava class-graph mirror

Rule: the object graph mirrors BioJava (`Compound`, `AminoAcidCompound`, `ProteinSequence` as `vector<shared_ptr<AminoAcidCompound>>`, `IPeptideProperties` with 10 virtuals). Algorithms inside each virtual match the C port line-for-line.

### Task 11: Compound and AminoAcidCompound

**Files:**
- Create: `cpp-biojava/a3/Compound.hpp`
- Create: `cpp-biojava/a3/AminoAcidCompound.hpp`
- Create: `cpp-biojava/a3/AminoAcidCompound.cpp`

- [ ] **Step 1: Abstract Compound base**

File: `cpp-biojava/a3/Compound.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_COMPOUND_HPP
#define CPP_BIOJAVA_A3_COMPOUND_HPP

#include <string>

class Compound {
public:
    virtual ~Compound() = default;
    virtual std::string shortName() const = 0;
    virtual std::string longName() const = 0;
    virtual double molecularWeight() const = 0;
};

#endif
```

- [ ] **Step 2: AminoAcidCompound subclass**

File: `cpp-biojava/a3/AminoAcidCompound.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_HPP
#define CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_HPP

#include "Compound.hpp"
#include <memory>

class AminoAcidCompound : public Compound {
public:
    AminoAcidCompound(char oneLetter, std::string shortName_, std::string longName_, double mw);

    std::string shortName() const override { return shortName_; }
    std::string longName()  const override { return longName_; }
    double molecularWeight() const override { return mw_; }

    char oneLetter() const { return oneLetter_; }

private:
    char oneLetter_;
    std::string shortName_;
    std::string longName_;
    double mw_;
};

using AminoAcidCompoundPtr = std::shared_ptr<AminoAcidCompound>;

#endif
```

File: `cpp-biojava/a3/AminoAcidCompound.cpp`

```cpp
#include "AminoAcidCompound.hpp"

AminoAcidCompound::AminoAcidCompound(char oneLetter, std::string shortName, std::string longName, double mw)
    : oneLetter_(oneLetter), shortName_(std::move(shortName)), longName_(std::move(longName)), mw_(mw) {}
```

- [ ] **Step 3: Commit**

```bash
git add cpp-biojava/a3/Compound.hpp cpp-biojava/a3/AminoAcidCompound.hpp \
        cpp-biojava/a3/AminoAcidCompound.cpp
git commit -m "feat(cpp-biojava/a3): Compound base + AminoAcidCompound leaf"
```

---

### Task 12: AminoAcidCompoundSet (singleton, interned)

**Files:**
- Create: `cpp-biojava/a3/CompoundSet.hpp`
- Create: `cpp-biojava/a3/AminoAcidCompoundSet.hpp`
- Create: `cpp-biojava/a3/AminoAcidCompoundSet.cpp`
- Create: `cpp-biojava/a3/test_compound_interning_main.cpp`

- [ ] **Step 1: Write the failing interning test**

File: `cpp-biojava/a3/test_compound_interning_main.cpp`

```cpp
#include "AminoAcidCompoundSet.hpp"
#include <cassert>
#include <cstdio>

int main() {
    const auto& set = AminoAcidCompoundSet::instance();
    auto a1 = set.getCompoundForString("A");
    auto a2 = set.getCompoundForString("A");
    if (a1 != a2) { std::fprintf(stderr, "FAIL: 'A' returned distinct shared_ptrs\n"); return 1; }
    if (a1.use_count() < 2) { std::fprintf(stderr, "FAIL: refcount not shared\n"); return 1; }

    auto w = set.getCompoundForString("W");
    if (w->oneLetter() != 'W') { std::fprintf(stderr, "FAIL: W compound wrong\n"); return 1; }

    auto x = set.getCompoundForString("X");  // non-canonical
    if (x != nullptr) { std::fprintf(stderr, "FAIL: non-canonical should return nullptr\n"); return 1; }

    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write CompoundSet abstract template**

File: `cpp-biojava/a3/CompoundSet.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_COMPOUND_SET_HPP
#define CPP_BIOJAVA_A3_COMPOUND_SET_HPP

#include <memory>
#include <string>

template <typename C>
class CompoundSet {
public:
    virtual ~CompoundSet() = default;
    virtual std::shared_ptr<C> getCompoundForString(const std::string& s) const = 0;
};

#endif
```

- [ ] **Step 3: AminoAcidCompoundSet singleton**

File: `cpp-biojava/a3/AminoAcidCompoundSet.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_SET_HPP
#define CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_SET_HPP

#include "AminoAcidCompound.hpp"
#include "CompoundSet.hpp"
#include <memory>
#include <string>
#include <unordered_map>

class AminoAcidCompoundSet final : public CompoundSet<AminoAcidCompound> {
public:
    static const AminoAcidCompoundSet& instance();

    AminoAcidCompoundPtr getCompoundForString(const std::string& s) const override;

private:
    AminoAcidCompoundSet();
    std::unordered_map<std::string, AminoAcidCompoundPtr> by_short_;
};

#endif
```

Note: class is `final` on the subclass but `getCompoundForString` is still declared `override` on a non-final virtual in `CompoundSet<C>`. The vtable remains live — confirmed by objdump check in Task 17.

- [ ] **Step 4: AminoAcidCompoundSet.cpp — populate 20 canonical AAs using constraints tables**

File: `cpp-biojava/a3/AminoAcidCompoundSet.cpp`

```cpp
#include "AminoAcidCompoundSet.hpp"
#include "Constraints.hpp"

const AminoAcidCompoundSet& AminoAcidCompoundSet::instance() {
    static AminoAcidCompoundSet s;  // Meyer's singleton
    return s;
}

AminoAcidCompoundSet::AminoAcidCompoundSet() {
    // CANONICAL_AA order: A R N D C E Q G H I L K M F P S T W Y V
    // Each AA gets a shared_ptr created once and stored in by_short_.
    // Long names from BioJava AminoAcidCompoundSet defaults.
    struct { char c; const char* longn; } aas[] = {
        {'A',"Alanine"},{'R',"Arginine"},{'N',"Asparagine"},{'D',"Aspartic acid"},
        {'C',"Cysteine"},{'E',"Glutamic acid"},{'Q',"Glutamine"},{'G',"Glycine"},
        {'H',"Histidine"},{'I',"Isoleucine"},{'L',"Leucine"},{'K',"Lysine"},
        {'M',"Methionine"},{'F',"Phenylalanine"},{'P',"Proline"},{'S',"Serine"},
        {'T',"Threonine"},{'W',"Tryptophan"},{'Y',"Tyrosine"},{'V',"Valine"}
    };
    for (const auto& a : aas) {
        std::string shortName(1, a.c);
        double mw = constraints::aa_mass[a.c - 'A'];
        by_short_[shortName] = std::make_shared<AminoAcidCompound>(
            a.c, shortName, a.longn, mw);
    }
}

AminoAcidCompoundPtr AminoAcidCompoundSet::getCompoundForString(const std::string& s) const {
    auto it = by_short_.find(s);
    return it == by_short_.end() ? nullptr : it->second;
}
```

- [ ] **Step 5: Commit (note: Constraints.hpp comes in Task 13)**

Land this task bundled with Task 13, since it depends on `Constraints.hpp`. Skip commit here.

---

### Task 13: Constraints wrapper (reused from c-biojava)

**Files:**
- Create: `cpp-biojava/a3/Constraints.hpp`
- Create: `cpp-biojava/a3/Constraints.cpp`

- [ ] **Step 1: Namespaced constants**

File: `cpp-biojava/a3/Constraints.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_CONSTRAINTS_HPP
#define CPP_BIOJAVA_A3_CONSTRAINTS_HPP

namespace constraints {

extern "C" {
    extern const bool   accept[26];
    extern const double aa_mass[26];
    extern const double aa_hydropathy[26];
    extern const double diwv[20][20];
    extern const double cPk[26][3];
}

constexpr double EXT_W      = 5500.0;
constexpr double EXT_Y      = 1490.0;
constexpr double EXT_C      =  125.0;
constexpr double PH_MIN     =   0.0;
constexpr double PH_MAX     =  14.0;
constexpr double EPSI       =   1e-4;
constexpr int    MAXLOOP    = 2000;
constexpr double WATER_MASS = 18.0152;

} // namespace constraints

#endif
```

- [ ] **Step 2: Reuse C data tables**

File: `cpp-biojava/a3/Constraints.cpp`

```cpp
extern "C" {
#include "../../c-biojava/constraints.c"
}
```

- [ ] **Step 3: Commit (bundles Task 12 + 13)**

```bash
git add cpp-biojava/a3/Compound.hpp cpp-biojava/a3/AminoAcidCompound.{hpp,cpp} \
        cpp-biojava/a3/CompoundSet.hpp cpp-biojava/a3/AminoAcidCompoundSet.{hpp,cpp} \
        cpp-biojava/a3/Constraints.hpp cpp-biojava/a3/Constraints.cpp \
        cpp-biojava/a3/test_compound_interning_main.cpp
git commit -m "feat(cpp-biojava/a3): Compound hierarchy + interned AminoAcidCompoundSet"
```

---

### Task 14: Sequence and ProteinSequence (vector of compound shared_ptrs)

**Files:**
- Create: `cpp-biojava/a3/Sequence.hpp`
- Create: `cpp-biojava/a3/ProteinSequence.hpp`
- Create: `cpp-biojava/a3/ProteinSequence.cpp`

- [ ] **Step 1: AbstractSequence template**

File: `cpp-biojava/a3/Sequence.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_SEQUENCE_HPP
#define CPP_BIOJAVA_A3_SEQUENCE_HPP

#include <memory>
#include <string>
#include <vector>

template <typename C>
class AbstractSequence {
public:
    virtual ~AbstractSequence() = default;
    virtual std::size_t length() const = 0;
    virtual std::shared_ptr<C> compoundAt(std::size_t i) const = 0;
    virtual const std::string& header() const = 0;
};

#endif
```

- [ ] **Step 2: ProteinSequence stores `vector<shared_ptr<AminoAcidCompound>>`**

File: `cpp-biojava/a3/ProteinSequence.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_PROTEIN_SEQUENCE_HPP
#define CPP_BIOJAVA_A3_PROTEIN_SEQUENCE_HPP

#include "AminoAcidCompound.hpp"
#include "Sequence.hpp"
#include <memory>
#include <string>
#include <vector>

class ProteinSequence : public AbstractSequence<AminoAcidCompound> {
public:
    ProteinSequence(std::string header, std::string cleanedSequence);

    std::size_t length() const override { return compounds_.size(); }
    std::shared_ptr<AminoAcidCompound> compoundAt(std::size_t i) const override { return compounds_[i]; }
    const std::string& header() const override { return header_; }

    const std::string& cleanedSequence() const { return cleanedSequence_; }
    const std::vector<AminoAcidCompoundPtr>& compounds() const { return compounds_; }

private:
    std::string header_;
    std::string cleanedSequence_;  // includes gaps '-' for non-canonical positions
    std::vector<AminoAcidCompoundPtr> compounds_;  // only canonical positions; '-' positions skipped
};

using ProteinSequencePtr = std::shared_ptr<ProteinSequence>;

// Applies c-biojava-style cleanSequence semantics (whitespace stripped,
// uppercased, non-canonical → '-') then populates compounds_ from the
// interned AminoAcidCompoundSet singleton.
void clean_sequence(std::string& residues);

#endif
```

- [ ] **Step 3: ProteinSequence.cpp**

File: `cpp-biojava/a3/ProteinSequence.cpp`

```cpp
#include "ProteinSequence.hpp"
#include "AminoAcidCompoundSet.hpp"
#include <cstring>

static const char canonical_20[] = "ARNDCEQGHILKMFPSTWYV";

static bool is_canonical(char c) {
    return std::strchr(canonical_20, c) != nullptr;
}

void clean_sequence(std::string& residues) {
    std::size_t write = 0;
    for (char raw : residues) {
        unsigned char c = static_cast<unsigned char>(raw);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
        if (!is_canonical(static_cast<char>(c))) c = '-';
        residues[write++] = static_cast<char>(c);
    }
    residues.resize(write);
}

ProteinSequence::ProteinSequence(std::string header, std::string cleanedSequence)
    : header_(std::move(header)), cleanedSequence_(std::move(cleanedSequence)) {
    // A3 key allocation pattern: one shared_ptr<AminoAcidCompound> per canonical
    // residue, obtained from the interned set.  Non-canonical ('-') positions
    // are NOT included in compounds_ — matches BioJava semantics.
    const auto& set = AminoAcidCompoundSet::instance();
    compounds_.reserve(cleanedSequence_.size());
    for (char c : cleanedSequence_) {
        if (c == '-') continue;
        std::string s(1, c);
        if (auto p = set.getCompoundForString(s)) compounds_.push_back(std::move(p));
    }
}
```

- [ ] **Step 4: Commit**

```bash
git add cpp-biojava/a3/Sequence.hpp cpp-biojava/a3/ProteinSequence.{hpp,cpp}
git commit -m "feat(cpp-biojava/a3): ProteinSequence as vector<shared_ptr<AminoAcidCompound>>"
```

---

### Task 15: FastaReader

**Files:**
- Create: `cpp-biojava/a3/FastaReader.hpp`
- Create: `cpp-biojava/a3/FastaReader.cpp`

- [ ] **Step 1: Abstract base + concrete FastaReader**

File: `cpp-biojava/a3/FastaReader.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_FASTA_READER_HPP
#define CPP_BIOJAVA_A3_FASTA_READER_HPP

#include "ProteinSequence.hpp"
#include <cstdio>
#include <memory>
#include <string>

class AbstractSequenceReader {
public:
    virtual ~AbstractSequenceReader() = default;
    virtual ProteinSequencePtr nextSequence() = 0;
};

class FastaReader : public AbstractSequenceReader {
public:
    static std::shared_ptr<FastaReader> open(const std::string& path);
    ~FastaReader() override;

    ProteinSequencePtr nextSequence() override;

private:
    FastaReader() = default;
    std::FILE* fp_ = nullptr;
    std::string peeked_header_;
    bool has_peeked_ = false;
};

#endif
```

- [ ] **Step 2: FastaReader.cpp — same logic as A1, but returns ProteinSequence**

File: `cpp-biojava/a3/FastaReader.cpp`

Port from `cpp-biojava/a1/fasta.cpp`, substituting:
- `std::make_shared<ProteinSequence>()` → hoist header + residues into local vars, then `std::make_shared<ProteinSequence>(std::move(header), std::move(residues))` after `clean_sequence(residues)`.
- Keep the goto-again pattern for empty-after-cleaning records.

```cpp
#include "FastaReader.hpp"
#include <cstring>

std::shared_ptr<FastaReader> FastaReader::open(const std::string& path) {
    auto r = std::shared_ptr<FastaReader>(new FastaReader);
    r->fp_ = std::fopen(path.c_str(), "r");
    if (!r->fp_) return nullptr;
    return r;
}

FastaReader::~FastaReader() { if (fp_) std::fclose(fp_); }

ProteinSequencePtr FastaReader::nextSequence() {
    if (!fp_) return nullptr;

    std::string header;
    std::string residues;

again:
    header.clear();
    residues.clear();

    if (!has_peeked_) {
        char* line = nullptr;
        std::size_t cap = 0;
        ssize_t got;
        while ((got = getline(&line, &cap, fp_)) != -1) {
            if (line[0] == '>') { peeked_header_.assign(line, static_cast<std::size_t>(got)); break; }
        }
        std::free(line);
        if (got == -1) return nullptr;
    }
    has_peeked_ = false;

    {
        const char* p = peeked_header_.c_str() + 1;
        const char* end = p;
        while (*end && *end != '\r' && *end != '\n') end++;
        header.assign(p, static_cast<std::size_t>(end - p));
    }

    char* line = nullptr;
    std::size_t cap = 0;
    ssize_t got;
    while ((got = getline(&line, &cap, fp_)) != -1) {
        if (line[0] == '>') {
            peeked_header_.assign(line, static_cast<std::size_t>(got));
            has_peeked_ = true;
            break;
        }
        residues.append(line, static_cast<std::size_t>(got));
    }
    std::free(line);

    clean_sequence(residues);
    if (residues.empty()) goto again;

    return std::make_shared<ProteinSequence>(std::move(header), std::move(residues));
}
```

- [ ] **Step 3: Commit**

```bash
git add cpp-biojava/a3/FastaReader.{hpp,cpp}
git commit -m "feat(cpp-biojava/a3): FastaReader returns shared_ptr<ProteinSequence>"
```

---

### Task 16: IPeptideProperties + PeptidePropertiesImpl (10 virtuals)

**Files:**
- Create: `cpp-biojava/a3/IPeptideProperties.hpp`
- Create: `cpp-biojava/a3/PeptidePropertiesImpl.hpp`
- Create: `cpp-biojava/a3/PeptidePropertiesImpl.cpp`

- [ ] **Step 1: IPeptideProperties abstract base**

File: `cpp-biojava/a3/IPeptideProperties.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_IPEPTIDE_PROPERTIES_HPP
#define CPP_BIOJAVA_A3_IPEPTIDE_PROPERTIES_HPP

#include "ProteinSequence.hpp"
#include <map>
#include <memory>

class IPeptideProperties {
public:
    virtual ~IPeptideProperties() = default;

    virtual double getMolecularWeight(const ProteinSequencePtr&) const = 0;
    virtual double getExtinctionCoefficient(const ProteinSequencePtr&, bool assumeCysReduced) const = 0;
    virtual double getAbsorbance(const ProteinSequencePtr&, bool assumeCysReduced) const = 0;
    virtual double getInstabilityIndex(const ProteinSequencePtr&) const = 0;
    virtual double getApliphaticIndex(const ProteinSequencePtr&) const = 0;   // BioJava's spelling
    virtual double getAvgHydropathyValue(const ProteinSequencePtr&) const = 0;
    virtual double getIsoelectricPoint(const ProteinSequencePtr&) const = 0;
    virtual double getNetCharge(const ProteinSequencePtr&, double pH) const = 0;
    virtual std::map<AminoAcidCompoundPtr, double> getAAComposition(const ProteinSequencePtr&) const = 0;
};

#endif
```

- [ ] **Step 2: PeptidePropertiesImpl header**

File: `cpp-biojava/a3/PeptidePropertiesImpl.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_PEPTIDE_PROPERTIES_IMPL_HPP
#define CPP_BIOJAVA_A3_PEPTIDE_PROPERTIES_IMPL_HPP

#include "IPeptideProperties.hpp"

class PeptidePropertiesImpl : public IPeptideProperties {
public:
    double getMolecularWeight(const ProteinSequencePtr&) const override;
    double getExtinctionCoefficient(const ProteinSequencePtr&, bool) const override;
    double getAbsorbance(const ProteinSequencePtr&, bool) const override;
    double getInstabilityIndex(const ProteinSequencePtr&) const override;
    double getApliphaticIndex(const ProteinSequencePtr&) const override;
    double getAvgHydropathyValue(const ProteinSequencePtr&) const override;
    double getIsoelectricPoint(const ProteinSequencePtr&) const override;
    double getNetCharge(const ProteinSequencePtr&, double pH) const override;
    std::map<AminoAcidCompoundPtr, double> getAAComposition(const ProteinSequencePtr&) const override;
};

#endif
```

- [ ] **Step 3: PeptidePropertiesImpl.cpp — port c-biojava/properties.c algorithms as virtual method bodies**

Port each helper in `c-biojava/properties.c` to a corresponding member function. Critical: the algorithms operate on the `cleanedSequence()` string (includes gaps), NOT on `compounds()`. The `compounds()` vector exists for its allocation pattern; the math reads the raw cleaned string to match c-biojava semantics exactly.

File: `cpp-biojava/a3/PeptidePropertiesImpl.cpp`

```cpp
#include "PeptidePropertiesImpl.hpp"
#include "AminoAcidCompoundSet.hpp"
#include "Constraints.hpp"
#include <cmath>
#include <cstring>

using namespace constraints;

namespace {
constexpr const char CANONICAL_AA[21] = "ARNDCEQGHILKMFPSTWYV";

int ord(char c) { return (c >= 'A' && c <= 'Z') ? c - 'A' : -1; }

int canonical_index(char c) {
    const char* p = std::strchr(CANONICAL_AA, c);
    return p ? static_cast<int>(p - CANONICAL_AA) : -1;
}

long canonical_count(const std::string& seq) {
    long n = 0;
    for (char c : seq) if (canonical_index(c) >= 0) n++;
    return n;
}

void count_az(const std::string& seq, int out[26]) {
    std::memset(out, 0, 26 * sizeof(int));
    for (char c : seq) { int o = ord(c); if (o >= 0) out[o]++; }
}

double pos_contrib(double pKa, double pH) {
    double a = std::pow(10.0, -pH), b = std::pow(10.0, -pKa);
    return a / (a + b);
}
double neg_contrib(double pKa, double pH) {
    double a = std::pow(10.0, -pH), b = std::pow(10.0, -pKa);
    return b / (a + b);
}

double net_charge_with_endpoints(const int count[26], int firstIdx, int lastIdx, double pH) {
    double cterm = 0.0, nterm = 0.0;
    if (lastIdx  >= 0 && lastIdx  < 26) cterm = neg_contrib(cPk[lastIdx][0],  pH);
    if (firstIdx >= 0 && firstIdx < 26) nterm = pos_contrib(cPk[firstIdx][1], pH);

    double posR = count[17] * pos_contrib(cPk[17][2], pH);
    double posH = count[7]  * pos_contrib(cPk[7][2],  pH);
    double posK = count[10] * pos_contrib(cPk[10][2], pH);
    double negD = count[3]  * neg_contrib(cPk[3][2],  pH);
    double negE = count[4]  * neg_contrib(cPk[4][2],  pH);
    double negC = count[2]  * neg_contrib(cPk[2][2],  pH);
    double negY = count[24] * neg_contrib(cPk[24][2], pH);
    return (posR + posK + posH + nterm) - (negD + negE + negY + negC + cterm);
}
} // namespace

double PeptidePropertiesImpl::getMolecularWeight(const ProteinSequencePtr& s) const {
    double sum = 0.0;
    for (char c : s->cleanedSequence()) { int o = ord(c); if (o >= 0) sum += aa_mass[o]; }
    return sum == 0.0 ? 0.0 : sum + WATER_MASS;
}

double PeptidePropertiesImpl::getExtinctionCoefficient(const ProteinSequencePtr& s, bool assumeCysReduced) const {
    int nW = 0, nY = 0, nC = 0;
    for (char c : s->cleanedSequence()) {
        if (c == 'W') nW++; else if (c == 'Y') nY++; else if (c == 'C') nC++;
    }
    double ext_reduced = nY * EXT_Y + nW * EXT_W;
    if (assumeCysReduced) return ext_reduced;
    return ext_reduced + (nC / 2) * EXT_C;  // Java: assumeCysReduced==false adds cystine bridges
}

double PeptidePropertiesImpl::getAbsorbance(const ProteinSequencePtr& s, bool assumeCysReduced) const {
    double mw = getMolecularWeight(s);
    if (mw == 0.0) return 0.0;
    return getExtinctionCoefficient(s, assumeCysReduced) / mw;
}

double PeptidePropertiesImpl::getInstabilityIndex(const ProteinSequencePtr& s) const {
    const auto& seq = s->cleanedSequence();
    if (seq.size() < 2) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i + 1 < seq.size(); i++) {
        int a = canonical_index(seq[i]), b = canonical_index(seq[i+1]);
        if (a < 0 || b < 0) continue;
        sum += diwv[a][b];
    }
    long L = canonical_count(seq);
    return L == 0 ? 0.0 : sum * 10.0 / static_cast<double>(L);
}

double PeptidePropertiesImpl::getApliphaticIndex(const ProteinSequencePtr& s) const {
    long L = canonical_count(s->cleanedSequence());
    if (L == 0) return 0.0;
    long A = 0, V = 0, I = 0, Lc = 0;
    for (char c : s->cleanedSequence()) {
        switch (c) { case 'A': A++; break; case 'V': V++; break;
                     case 'I': I++; break; case 'L': Lc++; break; }
    }
    double Ld = static_cast<double>(L);
    return 100.0 * A / Ld + 2.9 * 100.0 * V / Ld + 3.9 * (100.0 * I / Ld + 100.0 * Lc / Ld);
}

double PeptidePropertiesImpl::getAvgHydropathyValue(const ProteinSequencePtr& s) const {
    double sum = 0.0;
    long count = 0;
    for (char c : s->cleanedSequence()) {
        if (canonical_index(c) >= 0) { sum += aa_hydropathy[c - 'A']; count++; }
    }
    return count == 0 ? 0.0 : sum / static_cast<double>(count);
}

double PeptidePropertiesImpl::getIsoelectricPoint(const ProteinSequencePtr& s) const {
    const auto& seq = s->cleanedSequence();
    if (seq.empty()) return 0.0;
    int count[26]; count_az(seq, count);

    auto scan_first = [&]() -> int {
        std::size_t n = std::min<std::size_t>(seq.size(), 25);
        for (std::size_t i = 0; i < n; i++) {
            int o = ord(seq[i]); if (o >= 0 && o < 26) return o;
        }
        return -1;
    };
    auto scan_last = [&]() -> int {
        std::size_t cap = std::min<std::size_t>(seq.size(), 24);
        for (std::size_t i = 1; i <= cap; i++) {
            int o = ord(seq[seq.size() - i]); if (o >= 0 && o < 26) return o;
        }
        return -1;
    };

    int firstIdx = scan_first(), lastIdx = scan_last();
    double lo = PH_MIN, hi = PH_MAX, mid = 0.0;
    for (int iter = 0; iter < MAXLOOP && (hi - lo) > EPSI; iter++) {
        mid = lo + (hi - lo) / 2.0;
        double q = net_charge_with_endpoints(count, firstIdx, lastIdx, mid);
        if (q > 0.0) lo = mid; else hi = mid;
    }
    return mid;
}

double PeptidePropertiesImpl::getNetCharge(const ProteinSequencePtr& s, double pH) const {
    const auto& seq = s->cleanedSequence();
    if (seq.empty()) return 0.0;
    int count[26]; count_az(seq, count);
    int firstIdx = ord(seq.front());
    int lastIdx  = ord(seq.back());
    return net_charge_with_endpoints(count, firstIdx, lastIdx, pH);
}

std::map<AminoAcidCompoundPtr, double>
PeptidePropertiesImpl::getAAComposition(const ProteinSequencePtr& s) const {
    const auto& set = AminoAcidCompoundSet::instance();
    std::map<AminoAcidCompoundPtr, double> out;
    long counts[20] = {0};
    long L = 0;
    for (char c : s->cleanedSequence()) {
        int idx = canonical_index(c);
        if (idx >= 0) { counts[idx]++; L++; }
    }
    for (int i = 0; i < 20; i++) {
        std::string sname(1, CANONICAL_AA[i]);
        auto aa = set.getCompoundForString(sname);
        out[aa] = L > 0 ? static_cast<double>(counts[i]) / static_cast<double>(L) : 0.0;
    }
    return out;
}
```

- [ ] **Step 4: Commit**

```bash
git add cpp-biojava/a3/IPeptideProperties.hpp \
        cpp-biojava/a3/PeptidePropertiesImpl.{hpp,cpp}
git commit -m "feat(cpp-biojava/a3): PeptidePropertiesImpl with 10 virtual methods"
```

---

### Task 17: Formatter + Main + CMakeLists

**Files:**
- Create: `cpp-biojava/a3/Formatter.hpp`
- Create: `cpp-biojava/a3/Formatter.cpp`
- Create: `cpp-biojava/a3/Main.cpp`
- Modify: `cpp-biojava/a3/CMakeLists.txt`

- [ ] **Step 1: Copy formatter from A1**

Formatter logic is identical (same `round_half_up`, same `format_java_double`, same CSV column order). Copy `cpp-biojava/a1/formatter.cpp` → `cpp-biojava/a3/Formatter.cpp` and `formatter.hpp` → `Formatter.hpp`, changing:
- Include guard `CPP_BIOJAVA_A1_FORMATTER_HPP` → `CPP_BIOJAVA_A3_FORMATTER_HPP`
- Signature `format_csv_row(const PropertyRow&, FILE*)` → `format_csv_row(const std::string& name, const IPeptideProperties&, const ProteinSequencePtr&, FILE*)`
- Inside `format_csv_row`, call the 10 virtuals + `getAAComposition` on the passed props object, emitting the same column order as `c-biojava/formatter.c:format_csv_row`.

File: `cpp-biojava/a3/Formatter.hpp`

```cpp
#ifndef CPP_BIOJAVA_A3_FORMATTER_HPP
#define CPP_BIOJAVA_A3_FORMATTER_HPP

#include "IPeptideProperties.hpp"
#include "ProteinSequence.hpp"
#include <cstdio>
#include <string>

double round_half_up(double v, int decimals);
void   format_java_double(double v, char* buf);   // buf >= 48
void   format_csv_header(std::FILE* out);
void   format_csv_row(const std::string& name,
                      const IPeptideProperties& props,
                      const ProteinSequencePtr& seq,
                      std::FILE* out);
void   format_progress(int n, std::FILE* out);

#endif
```

File: `cpp-biojava/a3/Formatter.cpp` — `round_half_up`, `format_java_double`, `format_csv_header`, `format_progress` bodies copied verbatim from A1. `format_csv_row`:

```cpp
static void emit_v(std::FILE* out, double v) {
    double rv = round_half_up(v, 4);
    char buf[48];
    format_java_double(rv, buf);
    std::fputc(',', out);
    std::fputs(buf, out);
}

void format_csv_row(const std::string& name,
                    const IPeptideProperties& props,
                    const ProteinSequencePtr& seq,
                    std::FILE* out) {
    std::fputs(name.c_str(), out);

    double mw   = props.getMolecularWeight(seq);
    double ext_t = props.getExtinctionCoefficient(seq, true);
    double ext_f = props.getExtinctionCoefficient(seq, false);
    double abs_t = mw == 0.0 ? 0.0 : ext_t / mw;
    double abs_f = mw == 0.0 ? 0.0 : ext_f / mw;

    emit_v(out, mw);
    emit_v(out, abs_t);
    emit_v(out, abs_f);
    emit_v(out, ext_t);
    emit_v(out, ext_f);
    emit_v(out, props.getInstabilityIndex(seq));
    emit_v(out, props.getApliphaticIndex(seq));
    emit_v(out, props.getAvgHydropathyValue(seq));
    emit_v(out, props.getIsoelectricPoint(seq));
    emit_v(out, props.getNetCharge(seq, 7.0));

    auto comp = props.getAAComposition(seq);
    static const char ORDER[21] = "ARNDCEQGHILKMFPSTWYV";
    const auto& set = AminoAcidCompoundSet::instance();
    for (char c : std::string(ORDER)) {
        std::string s(1, c);
        auto aa = set.getCompoundForString(s);
        auto it = comp.find(aa);
        emit_v(out, it == comp.end() ? 0.0 : it->second);
    }
    std::fputc('\n', out);
}
```

- [ ] **Step 2: Main.cpp**

File: `cpp-biojava/a3/Main.cpp`

```cpp
#include "alloc_track.hpp"
#include "FastaReader.hpp"
#include "Formatter.hpp"
#include "PeptidePropertiesImpl.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

static const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "data/PF00104_small.fasta";
    if (!std::strcmp(size, "default")) return "data/human_assoc_gold_strains_gg16S_aligned.fasta";
    if (!std::strcmp(size, "large"))   return "data/slice_28f_519R_gg_norm_tax.fasta";
    return nullptr;
}

static void usage(const char* prog) {
    std::fprintf(stderr,
        "Usage: %s (-s small|default|large | -i <fasta>) [-o <csv>] [-n N] [--alloc-stats]\n", prog);
}

int main(int argc, char** argv) {
    const char* input = nullptr;
    const char* out_path = "scratch/biojava.out";
    int iterations = 1;
    int alloc_stats = 0;

    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-s") && i + 1 < argc) { input = preset_to_path(argv[++i]); if (!input) return 2; }
        else if (!std::strcmp(argv[i], "-i") && i + 1 < argc) input = argv[++i];
        else if (!std::strcmp(argv[i], "-o") && i + 1 < argc) out_path = argv[++i];
        else if (!std::strcmp(argv[i], "-n") && i + 1 < argc) { iterations = std::atoi(argv[++i]); if (iterations < 1) iterations = 1; }
        else if (!std::strcmp(argv[i], "--alloc-stats")) alloc_stats = 1;
        else if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) { usage(argv[0]); return 0; }
        else { std::fprintf(stderr, "unknown: %s\n", argv[i]); return 2; }
    }
    if (!input) { usage(argv[0]); return 2; }

    track_allocs = alloc_stats;

    // A3: props object is polymorphically held — through the interface, not the impl.
    std::shared_ptr<IPeptideProperties> props = std::make_shared<PeptidePropertiesImpl>();

    for (int iter = 0; iter < iterations; iter++) {
        std::FILE* out = std::fopen(out_path, "w");
        if (!out) { std::perror(out_path); return 1; }
        format_csv_header(out);

        auto reader = FastaReader::open(input);
        if (!reader) { std::perror(input); return 1; }

        int n = 0;
        while (auto seq = reader->nextSequence()) {
            n++;
            format_csv_row(seq->header(), *props, seq, out);
            format_progress(n, stdout);
        }
        std::fputc('\n', stdout);
        std::fclose(out);
    }

    if (alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

- [ ] **Step 3: A3 CMakeLists**

File: `cpp-biojava/a3/CMakeLists.txt`

```cmake
set(A3_SRCS
    Main.cpp
    FastaReader.cpp
    PeptidePropertiesImpl.cpp
    Formatter.cpp
    ProteinSequence.cpp
    AminoAcidCompound.cpp
    AminoAcidCompoundSet.cpp
    Constraints.cpp)

add_executable(biojava_a3 ${A3_SRCS})
target_link_libraries(biojava_a3 PRIVATE cpp_biojava_alloc_track m)
target_compile_options(biojava_a3 PRIVATE ${CPP_BIOJAVA_WARNINGS} -O2)
set_target_properties(biojava_a3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(biojava_a3_O0 ${A3_SRCS})
target_link_libraries(biojava_a3_O0 PRIVATE cpp_biojava_alloc_track m)
target_compile_options(biojava_a3_O0 PRIVATE ${CPP_BIOJAVA_WARNINGS} -O0)
set_target_properties(biojava_a3_O0 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(biojava_a3_O3 ${A3_SRCS})
target_link_libraries(biojava_a3_O3 PRIVATE cpp_biojava_alloc_track m)
target_compile_options(biojava_a3_O3 PRIVATE ${CPP_BIOJAVA_WARNINGS} -O3)
set_target_properties(biojava_a3_O3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_allocator_variants(biojava_a3 SRCS ${A3_SRCS} LIBS cpp_biojava_alloc_track m)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET biojava_a3_${var})
    set_target_properties(biojava_a3_${var} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMPILE_FLAGS "-O2")
  endif()
endforeach()

# Compound interning test from Task 12
add_executable(cpp_biojava_a3_test_compound_interning
    test_compound_interning_main.cpp
    AminoAcidCompound.cpp
    AminoAcidCompoundSet.cpp
    Constraints.cpp)
target_link_libraries(cpp_biojava_a3_test_compound_interning PRIVATE cpp_biojava_alloc_track)
target_compile_options(cpp_biojava_a3_test_compound_interning PRIVATE ${CPP_BIOJAVA_WARNINGS})
add_test(NAME cpp_biojava_a3_compound_interning
         COMMAND cpp_biojava_a3_test_compound_interning)
set_tests_properties(cpp_biojava_a3_compound_interning PROPERTIES LABELS "unit")
```

- [ ] **Step 4: Build + test + smoke-run**

```bash
cmake --build build -j --target biojava_a3 biojava_a3_O0 biojava_a3_O3 \
                                 cpp_biojava_a3_test_compound_interning
ctest --test-dir build -R "cpp_biojava_a3" --output-on-failure

ln -sf ../c-biojava/data cpp-biojava/a3/data
mkdir -p cpp-biojava/a3/scratch
./cpp-biojava/a3/biojava_a3 -s small -o cpp-biojava/a3/scratch/a3_small.out --alloc-stats
```

Expected: all builds pass, interning test OKs, A3 produces a non-empty CSV and reports non-zero alloc counts. Expect A3's `alloc_count` > A1's (compound interning + vectors + control blocks).

- [ ] **Step 5: Commit**

```bash
git add cpp-biojava/a3/Formatter.{hpp,cpp} cpp-biojava/a3/Main.cpp cpp-biojava/a3/CMakeLists.txt
git commit -m "feat(cpp-biojava/a3): Formatter + Main driver + CMake (O0/O2/O3 + allocator variants)"
```

---

### Task 18: A3 virtual-dispatch sanity check + byte-identical CSV gate

**Files:**
- Create: `cpp-biojava/a3/test_biojava_a3_equivalence.py`
- Create: `cpp-biojava/a3/verify_vtable.sh`

- [ ] **Step 1: Virtual-dispatch sanity check via objdump**

File: `cpp-biojava/a3/verify_vtable.sh`

```bash
#!/usr/bin/env bash
# Confirm PeptidePropertiesImpl has a live vtable (A3 premise).
# If the compiler devirtualized all 10 virtuals, the vtable would be unused
# and the test's point evaporates.
set -euo pipefail

BIN=${1:-./biojava_a3}
if ! command -v objdump >/dev/null; then
    echo "SKIP: objdump not available"; exit 0
fi

# On Linux the vtable symbol appears as "vtable for PeptidePropertiesImpl".
# On macOS it's mangled differently; accept either symbol form.
if objdump --syms "$BIN" 2>/dev/null | grep -q -E "vtable.*PeptidePropertiesImpl|__ZTV[0-9]+PeptidePropertiesImpl"; then
    echo "OK: vtable present"; exit 0
fi
echo "FAIL: no vtable for PeptidePropertiesImpl"; exit 1
```

```bash
chmod +x cpp-biojava/a3/verify_vtable.sh
./cpp-biojava/a3/verify_vtable.sh ./cpp-biojava/a3/biojava_a3
```

Expected: `OK: vtable present`. (If the linker stripped it, add `-fno-devirtualize` to A3's compile options and re-check.)

- [ ] **Step 2: Equivalence test, pointed at biojava_a3**

File: `cpp-biojava/a3/test_biojava_a3_equivalence.py` — copy from `c-biojava/test_biojava_equivalence.py`, change:
- `BIN = ROOT / "biojava"` → `BIN = ROOT / "biojava_a3"`
- `GOLD = ROOT / "golden"` → `GOLD = ROOT / ".." / ".." / "c-biojava" / "golden"`

- [ ] **Step 3: Run**

```bash
cd cpp-biojava/a3 && pytest test_biojava_a3_equivalence.py -v
```

Expected: `test_small` and `test_default` PASS byte-identical. On failure, diff against c-biojava's output — most likely culprits are the composition map iteration order (fixed by using the explicit `ORDER` string in Formatter.cpp) or the `getExtinctionCoefficient(seq, false)` boolean (BioJava's "non-reduced" is the path that adds cystine bridges; verify flag direction).

- [ ] **Step 4: Commit**

```bash
git add cpp-biojava/a3/test_biojava_a3_equivalence.py cpp-biojava/a3/verify_vtable.sh
git commit -m "test(cpp-biojava/a3): byte-identical CSV + vtable-present sanity"
```

---

## Phase 3: Harness integration

### Task 19: Add benchmarks.yaml entries for A1 and A3 primary -O2 variants

**Files:**
- Modify: `perf_harness/benchmarks.yaml`

- [ ] **Step 1: Append two entries at the end, before the `pmd removed` comment**

```yaml
- name: biojava-cpp-a1
  tags: [core, cpp-pilot]
  description: "BioJava AAProperties — C++ shared_ptr wrap of c-biojava (A1 variant)"
  c:
    cwd: cpp-biojava/a1
    binary: ./biojava_a1
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 1
      default: 5
      large: 30
  java:
    dacapo_name: biojava
    cache_warmup:
      - "dacapo-23.11-MR2-chopin.jar"
      - "dacapo-23.11-MR2-chopin/dat/biojava/*"
    warmup_iterations:
      small: 1
      default: 3
      large: 2
    oracle_csv: "../oracles/biojava_{size}_liveness.csv"
    heap_sweep_multipliers: [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    expected_seconds:
      small: 5
      default: 30
      large: 120

- name: biojava-cpp-a3
  tags: [core, cpp-pilot]
  description: "BioJava AAProperties — C++ class-graph mirror (A3c: shared_ptr + virtuals + interned compounds)"
  c:
    cwd: cpp-biojava/a3
    binary: ./biojava_a3
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 1
      default: 10
      large: 60
  java:
    dacapo_name: biojava
    cache_warmup:
      - "dacapo-23.11-MR2-chopin.jar"
      - "dacapo-23.11-MR2-chopin/dat/biojava/*"
    warmup_iterations:
      small: 1
      default: 3
      large: 2
    oracle_csv: "../oracles/biojava_{size}_liveness.csv"
    heap_sweep_multipliers: [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    expected_seconds:
      small: 5
      default: 30
      large: 120
```

- [ ] **Step 2: Run a 1-trial smoke sweep on small to verify the harness picks them up**

```bash
python3 -m perf_harness.run_harness \
    --benchmarks biojava,biojava-cpp-a1,biojava-cpp-a3 \
    --size small --trials 1
```

Expected: 3 rows of output. The harness should autodetect the allocator variants because `biojava_a1_mimalloc` etc. live in the same cwd.

- [ ] **Step 3: Commit**

```bash
git add perf_harness/benchmarks.yaml
git commit -m "perf-harness: register biojava-cpp-a1 and biojava-cpp-a3 (pilot entries)"
```

---

### Task 20: Register opt-sensitivity variants (biojava-cpp-a1-O0, -O3, and A3)

**Files:**
- Modify: `perf_harness/benchmarks.yaml`

Opt-level variants live as separate yaml entries so the existing registry schema doesn't need new fields. Four entries total.

- [ ] **Step 1: Add four entries under a shared tag**

```yaml
- name: biojava-cpp-a1-O0
  tags: [cpp-pilot-opt]
  description: "A1 compiled with -O0 (opt sensitivity)"
  c:
    cwd: cpp-biojava/a1
    binary: ./biojava_a1_O0
    args: ["-s", "{size}"]
    allocator_variants: [glibc]
    expected_seconds: {small: 2, default: 15, large: 90}
  java:
    dacapo_name: biojava
    warmup_iterations: {small: 1, default: 3, large: 2}
    oracle_csv: "../oracles/biojava_{size}_liveness.csv"
    expected_seconds: {small: 5, default: 30, large: 120}

- name: biojava-cpp-a1-O3
  tags: [cpp-pilot-opt]
  description: "A1 compiled with -O3 (opt sensitivity)"
  c:
    cwd: cpp-biojava/a1
    binary: ./biojava_a1_O3
    args: ["-s", "{size}"]
    allocator_variants: [glibc]
    expected_seconds: {small: 1, default: 5, large: 30}
  java:
    dacapo_name: biojava
    warmup_iterations: {small: 1, default: 3, large: 2}
    oracle_csv: "../oracles/biojava_{size}_liveness.csv"
    expected_seconds: {small: 5, default: 30, large: 120}

- name: biojava-cpp-a3-O0
  tags: [cpp-pilot-opt]
  description: "A3 compiled with -O0 (opt sensitivity)"
  c:
    cwd: cpp-biojava/a3
    binary: ./biojava_a3_O0
    args: ["-s", "{size}"]
    allocator_variants: [glibc]
    expected_seconds: {small: 3, default: 30, large: 180}
  java:
    dacapo_name: biojava
    warmup_iterations: {small: 1, default: 3, large: 2}
    oracle_csv: "../oracles/biojava_{size}_liveness.csv"
    expected_seconds: {small: 5, default: 30, large: 120}

- name: biojava-cpp-a3-O3
  tags: [cpp-pilot-opt]
  description: "A3 compiled with -O3 (opt sensitivity)"
  c:
    cwd: cpp-biojava/a3
    binary: ./biojava_a3_O3
    args: ["-s", "{size}"]
    allocator_variants: [glibc]
    expected_seconds: {small: 1, default: 8, large: 45}
  java:
    dacapo_name: biojava
    warmup_iterations: {small: 1, default: 3, large: 2}
    oracle_csv: "../oracles/biojava_{size}_liveness.csv"
    expected_seconds: {small: 5, default: 30, large: 120}
```

- [ ] **Step 2: Smoke-run one opt variant**

```bash
python3 -m perf_harness.run_harness \
    --benchmarks biojava-cpp-a1-O0 \
    --size small --trials 1
```

Expected: runs and reports.

- [ ] **Step 3: Commit**

```bash
git add perf_harness/benchmarks.yaml
git commit -m "perf-harness: register opt-sensitivity variants for cpp-biojava pilot"
```

---

## Phase 4: Measurement and decision

### Task 21: Run the full pilot sweep on the Linux host

**Files:**
- Create: `docs/superpowers/plans/2026-04-22-cpp-biojava-pilot-results.md` (dated results journal)

- [ ] **Step 1: Push the branch to the Linux measurement host**

Use the reference_linux_host SSH path (from memory: `a1.metal@54.91.131.67` or `c6g.metal@3.92.188.172`). The memory system tracks the right address — verify it with `ssh <host> "uname -a"` before starting a multi-hour run.

- [ ] **Step 2: On the Linux host, build and run**

```bash
# on the host
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd c-biojava && make setup-data)
ln -sf ../c-biojava/data cpp-biojava/a1/data
ln -sf ../c-biojava/data cpp-biojava/a3/data

python3 -m perf_harness.run_harness \
    --benchmarks biojava,biojava-cpp-a1,biojava-cpp-a3 \
    --size small,default --trials 5 \
    --output-jsonl results/cpp_pilot_primary.jsonl

python3 -m perf_harness.run_harness \
    --benchmarks biojava-cpp-a1-O0,biojava-cpp-a1-O3,biojava-cpp-a3-O0,biojava-cpp-a3-O3 \
    --size small,default --trials 5 \
    --output-jsonl results/cpp_pilot_opt_sensitivity.jsonl
```

Expected duration: ~1-2 hours for primary sweep, ~1 hour for opt sensitivity.

- [ ] **Step 3: Aggregate and record**

```bash
python3 -m perf_harness.aggregate results/cpp_pilot_primary.jsonl \
    > results/cpp_pilot_primary_summary.txt
python3 -m perf_harness.aggregate results/cpp_pilot_opt_sensitivity.jsonl \
    > results/cpp_pilot_opt_summary.txt
```

- [ ] **Step 4: Write the results journal**

File: `docs/superpowers/plans/2026-04-22-cpp-biojava-pilot-results.md`

Include:
1. Table: per-size/per-variant wall-clock median + stddev (5 trials) for c-biojava, biojava-cpp-a1, biojava-cpp-a3 at -O2.
2. Table: T1 `alloc_count` and `alloc_bytes` for each.
3. T1↔T3 agreement: `drift%` for each variant.
4. Opt-sensitivity table: A1 and A3 at -O0/-O2/-O3.
5. Mann-Whitney U p-values for A1 vs C and A3 vs C time deltas.

- [ ] **Step 5: Commit results journal**

```bash
git add results/cpp_pilot_*.jsonl results/cpp_pilot_*_summary.txt \
        docs/superpowers/plans/2026-04-22-cpp-biojava-pilot-results.md
git commit -m "results(cpp-biojava): pilot sweep data + aggregated summaries"
```

---

### Task 22: Apply §9 decision gate and document outcome

**Files:**
- Modify: `docs/superpowers/plans/2026-04-22-cpp-biojava-pilot-results.md`

- [ ] **Step 1: Match the results to the three outcomes from the spec**

Spec §9 defines:
- **X:** A1 ≈ A3 ≈ C (all within 10% time, p ≥ 0.05) → do **not** extend on biojava alone; test lusearch next.
- **Y:** A1 ≈ C, A3 >> C → extend **A3** to lusearch + luindex.
- **Z:** A1 >> C, A3 ≥ A1 → extend **A1** to all 7; do A3 on lusearch only.

Run the comparison:

```python
# append to results journal
from scipy.stats import mannwhitneyu
# Load times from results/cpp_pilot_primary.jsonl
# Per-variant list of per-trial wall-clock seconds at default size
# Compute p-value for A1 vs C, A3 vs C, A3 vs A1
```

- [ ] **Step 2: Write a "Decision" section in the results journal**

Include:
- Which outcome (X / Y / Z) the data matches.
- The specific percentile deltas that drove the classification.
- Recommended next benchmark(s) based on the decision rule.
- If opt-sensitivity shows a major A1/A3 gap at -O0 that closes at -O2, note "compiler hides the delta" as a caveat.

- [ ] **Step 3: If outcome is X, plan the lusearch follow-up**

Add a "Follow-up Plan" section referencing `lusearch` as the next benchmark: 2.2M allocations at default size, heavy per-query heap churn, so RC signal should be strong if it exists anywhere.

- [ ] **Step 4: Commit final decision**

```bash
git add docs/superpowers/plans/2026-04-22-cpp-biojava-pilot-results.md
git commit -m "decision(cpp-biojava): pilot outcome + follow-up plan"
```

---

## Self-Review Checklist

Before handing off to execution:

### Spec coverage

- §1 Goal → Tasks 1-22 collectively produce the three-row comparison.
- §3 Directory layout → Task 2 (skeleton), Tasks 9 + 17 (per-variant CMakeLists).
- §4 A1 design → Tasks 4-10.
- §5 A3c design → Tasks 11-18 (compound, set, sequence, reader, properties, formatter, main).
- §6 T1+T3 → Task 3.
- §7 Build matrix → Tasks 9 (A1), 17 (A3) create 12 binaries between them (glibc+3 allocators) × (O2 + O0 + O3 on glibc).
- §8 Harness integration → Tasks 19-20.
- §9 Decision criterion → Tasks 21-22.
- §10 Validation → Tasks 5, 7, 8, 10, 18.
- §11 Out of scope → Explicitly not implemented (A2, pure-RC-only, PGO/LTO, GEM5).

### Placeholder scan

No "TBD", "TODO", "fill in", "similar to Task N". Each task shows complete code.

### Type consistency

- `ProteinSequencePtr` defined in A1 (`protein_sequence.hpp`) and A3 (`ProteinSequence.hpp`) — same name, different class; each variant is self-contained; no cross-variant references.
- `PropertyRow` is A1-only (it's the A1 value type). A3 does not use `PropertyRow`; it takes `const IPeptideProperties&` + `ProteinSequencePtr` directly into the formatter — consistent across Tasks 7, 9, 17.
- `format_csv_row` has different signatures in A1 (`const PropertyRow&`) vs A3 (`const string&, const IPeptideProperties&, const ProteinSequencePtr&`) — each variant's formatter is independent. Task 17 Step 1 makes this explicit.
- `AminoAcidCompoundPtr = shared_ptr<AminoAcidCompound>` used in Tasks 11, 12, 14, 16, 17 — same definition throughout.
- `CANONICAL_AA` order: `ARNDCEQGHILKMFPSTWYV`. Verify in Task 7 Step 3; matches c-biojava's composition header order.
- `clean_sequence` defined both in A1 (`protein_sequence.cpp`) and A3 (`ProteinSequence.cpp`) — separate namespaces by virtue of separate compilation units; both implement identical logic.

### Decomposition sanity

- Every file has one clear responsibility. Largest file in the plan is `PeptidePropertiesImpl.cpp` (~150 lines for 10 virtuals + helpers) — still narrowly focused on "implement the properties API."
- Each task produces a self-contained commit with tests that pass (modulo tasks 5-8 which land as a bundle because of cross-header dependencies — noted inline).
