# cpp-graphchi Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build `benchmarks/cpp-graphchi/`, an idiomatic C++ port of DaCapo's `graphchi` ALS matrix-factorization benchmark that mirrors the Java/GraphChi + Commons Math class structure, preserves the per-update allocation churn, and matches DaCapo's stdout digest + the existing C-port RMSE goldens (single-threaded).

**Architecture:** Port *from the Java design outward* (the C port `c-graphchi/` is an algorithm + binary-format reference only). Class map: `GraphChiEngine` drives a single-threaded sliding-window sweep over `MemoryShard`s; per sub-interval it builds a `std::vector<ChiVertex>` window; `ALSMatrixFactorization::update` does a per-vertex 20×20 Cholesky solve via thin `RealMatrix`/`RealVector`/`CholeskyDecomposition` wrappers over Eigen dynamic matrices (heap-allocated → churn preserved). `JavaRandom` reproduces `java.util.Random`; the loader reads DaCapo's pre-sharded binary (`.adj` + zlib `.e4B` + `.intervalsjava`) with RAII + zlib, outside the timed region.

**Tech Stack:** C++17, Eigen (header-only, `find_path`), zlib, CMake + CTest, `cpp-common` (`alloc_track` T1, `mallinfo_check` T3), pytest for equivalence.

## Global Constraints

- **Namespace:** all port code in `namespace cpp_graphchi`.
- **ALS constants (verbatim):** `D = 20`, `LAMBDA = 0.065`, `niters = 5`. Default `nshards = 2` (`4` for `large`, which is out of scope).
- **Seed:** default RNG seed `42`. Factor-init order is **row-major over all N = NL+NR vertices** (vertex-major, dimension-minor) — must match `c-graphchi`.
- **Single-threaded only.** No thread pool / prefetcher. Document the divergence from Java's parallel executor in `FIDELITY.md`.
- **Eigen dynamic types only** (`Eigen::MatrixXd`/`VectorXd`) — never fixed-size `Matrix<double,20,20>`; fixed-size stack-allocates and destroys the per-update churn.
- **stdout is the digest surface.** Only the 6 DaCapo lines (§Task 9) may go to stdout; `--alloc-stats` → stderr, `--dump-rmse`/`--write-factors` → files.
- **DaCapo digests (must match exactly):** small `6a08dea2a5b755413590be90c078c46371a918ba`, default `126f6aeacab78c149301e53aad35bd5bfead5686`.
- **Build:** `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j` then `ctest --test-dir build --output-on-failure`, run from `benchmarks/`. Subdirs are guarded — a missing Eigen/zlib makes the port *skip*, not error.
- **Commit inside the `benchmarks/` submodule**, then bump the pointer in the parent repo. Warnings flags: `-Wall -Wextra -Wpedantic -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual`.
- **Data is gitignored.** Real runs need `dacapo-23.11-MR2-chopin/dat/graphchi/*` at `benchmarks/` root. Tests that need it must `skip` when absent.

---

## File Structure

```
benchmarks/cpp-graphchi/
├── CMakeLists.txt                      # guarded; Eigen via find_path, zlib
├── JAVA_ANALYSIS.md                    # Java workload audit
├── FIDELITY.md                         # validation status + repro + caveats
├── main.cpp                            # CLI, orchestration, DaCapo stdout, alloc glue
├── java_random.hpp                     # JavaRandom (header-only)
├── linalg.hpp                          # RealMatrix / RealVector / CholeskyDecomposition (Eigen)
├── chi_vertex.hpp                      # ChiEdge / ChiVertex (header-only)
├── huge_double_matrix.hpp             # HugeDoubleMatrix factor store (header-only)
├── graph_chi_context.hpp              # GraphChiContext (header-only, shared by als + engine)
├── vertex_interval.hpp                # VertexInterval (header-only)
├── memory_shard.hpp / .cpp            # MemoryShard: split CSR arrays + src_range
├── shard_loader.hpp / .cpp            # pre-sharded binary reader (RAII + zlib)
├── als_matrix_factorization.hpp / .cpp # ALSMatrixFactorization::update + RMSE
├── graph_chi_engine.hpp / .cpp        # sliding-window driver (single-threaded)
├── golden/                             # cpp-graphchi's own rmse_{small,default}.txt
├── scratch/.gitkeep                    # test scratch (gitignored contents)
├── test_java_random_main.cpp
├── test_linalg_main.cpp
├── test_data_types_main.cpp
├── test_memory_shard_main.cpp
├── test_shard_loader_main.cpp
├── test_engine_als_main.cpp
└── test_cpp_graphchi_equivalence.py
```

Header-only components (Tasks 2–4) are tested by standalone executables that link an INTERFACE lib carrying include dirs. `.cpp` components (Tasks 5–8) accrete into `cpp_graphchi_core`.

---

## Task 1: Scaffold, build wiring, stub main

**Files:**
- Create: `cpp-graphchi/CMakeLists.txt`, `cpp-graphchi/main.cpp`, `cpp-graphchi/JAVA_ANALYSIS.md`, `cpp-graphchi/scratch/.gitkeep`, `cpp-graphchi/golden/.gitkeep`
- Modify: `CMakeLists.txt` (root, line ~46 bench list)

**Interfaces:**
- Produces: CMake targets `cpp_graphchi` (executable), `cpp_graphchi_headers` (INTERFACE lib with include dirs `${CMAKE_CURRENT_SOURCE_DIR}` + `${EIGEN3_INCLUDE_DIR}`). Guard variables `EIGEN3_INCLUDE_DIR`, `ZLIB_FOUND`.

- [ ] **Step 1: Add cpp-graphchi to the root bench list**

In root `CMakeLists.txt`, the guarded list currently reads (around line 46):
```cmake
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava
               cpp-lusearch cpp-luindex cpp-sunflow)
```
Change the last line to add `cpp-graphchi`:
```cmake
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava
               cpp-lusearch cpp-luindex cpp-sunflow cpp-graphchi)
```

- [ ] **Step 2: Write `cpp-graphchi/CMakeLists.txt`**

```cmake
# cpp-graphchi — idiomatic C++ port of DaCapo's graphchi ALS benchmark.
# Mirrors edu.cmu.graphchi.* + Apache Commons Math in idiomatic C++.
# Guarded: if Eigen or zlib is unavailable the port is skipped, not an error.

find_path(EIGEN3_INCLUDE_DIR NAMES Eigen/Dense
    PATH_SUFFIXES eigen3
    HINTS ${CMAKE_CURRENT_SOURCE_DIR}/upstream/eigen
          /usr/local/opt/eigen/include
          /opt/homebrew/include
          /usr/include)
find_package(ZLIB QUIET)

if(NOT EIGEN3_INCLUDE_DIR OR NOT ZLIB_FOUND)
    message(STATUS
        "cpp-graphchi: skipping (Eigen=${EIGEN3_INCLUDE_DIR} ZLIB_FOUND=${ZLIB_FOUND})")
    return()
endif()
message(STATUS "cpp-graphchi: Eigen at ${EIGEN3_INCLUDE_DIR}")

set(CPP_GRAPHCHI_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Include-dir carrier for header-only components + tests.
add_library(cpp_graphchi_headers INTERFACE)
target_include_directories(cpp_graphchi_headers INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${EIGEN3_INCLUDE_DIR})

# Main executable (sources grow as later tasks add cpp_graphchi_core).
add_executable(cpp_graphchi main.cpp)
target_link_libraries(cpp_graphchi PRIVATE cpp_graphchi_headers ZLIB::ZLIB)
target_compile_options(cpp_graphchi PRIVATE ${CPP_GRAPHCHI_WARNINGS})
set_target_properties(cpp_graphchi PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
```

- [ ] **Step 3: Write stub `cpp-graphchi/main.cpp`**

```cpp
// cpp-graphchi — DaCapo graphchi ALS port (idiomatic C++). Stub main;
// orchestration is wired in Task 9.
#include <cstdio>
#include <cstring>

namespace {
void usage(const char* argv0) {
    std::fprintf(stderr,
        "Usage: %s [-s small|default] [-t 1] [-n N] [--seed N] "
        "[--alloc-stats] [--dump-rmse FILE] [--write-factors PFX] "
        "[--dataset PATH] [--nshards N]\n", argv0);
}
}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) {
            usage(argv[0]);
            return 0;
        }
    }
    std::fprintf(stderr, "cpp-graphchi: not yet implemented (Task 9)\n");
    return 0;
}
```

- [ ] **Step 4: Write `cpp-graphchi/JAVA_ANALYSIS.md` skeleton**

```markdown
# graphchi — Java Workload Analysis (for cpp-graphchi)

**Entry point:** `edu.cmu.graphchi.apps.ALSMatrixFactorization` (DaCapo `graphchi`).
**Upstream:** GraphChi-Java 0.2.2 + Apache Commons Math (`org.apache.commons.math.*`).

## Constants (disassembled from graphchi-0.2.2.jar)
- `D = 20`, `LAMBDA = 0.065`, `niters = 5`.
- `setEnableDeterministicExecution(false)` — Java is non-deterministic across threads.
- Initial factors: `HugeDoubleMatrix.randomize(0,1)` via `new java.util.Random()` (wall-clock seeded upstream; we pin seed 42).

## Sizes (META-INF/cnf/graphchi.cnf)
| size | input | nshards |
|---|---|---|
| small | netflix_mm_10K (9789×8, 10K ratings) | 2 |
| default | netflix_mm_1M (284808×241, 1M ratings) | 2 |
| large | netflix_mm (99M ratings) | 4 (out of scope) |

## Stages
1. `createSharder()` finds pre-built shards → prints `Found shards -- no need to preprocess` (sharding excluded from timed region).
2. Init latent factors (untimed).
3. 5 ALS iterations over the sliding-window engine (timed).
4. `checksumMatrices()` → prints `Left <NL>, Right <NR>` (vertex counts — deterministic; the digest surface).

## Hidden workload shape
- Per vertex update: `new BlockRealMatrix(20,20)` + `new ArrayRealVector(20)` + `CholeskyDecompositionImpl` → per-update heap churn (the crux; see design §3).
- Per sub-interval: fresh `ChiVertex[]` + per-vertex `ChiEdge[]`.
- Engine dominates runtime (BAL rank 1/20, BGF 3/20), not the ALS math.

## Binary shard format (from c-graphchi/chi_binary.c)
- `<base>.matrixinfo` — text `NL NR NNZ`.
- `<base>.<nshards>.intervalsjava` — one last-vid (inclusive) per shard.
- `<base>.edata_java.<k>_<nshards>.adj` — varint adjacency (see Task 6).
- `<base>.edata_java.e4B.<k>_<nshards>.Z._blockdir_4194304/<n>` — zlib blocks of 4-byte LE floats.
- `<base>.edata_java.e4B.<k>_<nshards>.size` — uncompressed byte count.

## Reference command (Java, non-deterministic — not an RMSE oracle)
`java -jar dacapo-23.11-MR2-chopin.jar graphchi -s small`
```

- [ ] **Step 5: Create scratch/golden placeholders and .gitignore for scratch**

Run:
```bash
cd benchmarks/cpp-graphchi
mkdir -p scratch golden
touch scratch/.gitkeep golden/.gitkeep
printf 'scratch/*\n!scratch/.gitkeep\n' > .gitignore
```

- [ ] **Step 6: Configure and build; verify the target exists and -h works**

Run (from `benchmarks/`):
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build build -j --target cpp_graphchi
./build/cpp-graphchi/cpp_graphchi -h
```
Expected: build succeeds; `-h` prints the usage line and exits 0. If CMake prints `cpp-graphchi: skipping`, install Eigen (`brew install eigen` / `apt install libeigen3-dev`) and re-configure.

- [ ] **Step 7: Commit**

```bash
cd benchmarks
git add CMakeLists.txt cpp-graphchi/CMakeLists.txt cpp-graphchi/main.cpp \
        cpp-graphchi/JAVA_ANALYSIS.md cpp-graphchi/.gitignore \
        cpp-graphchi/scratch/.gitkeep cpp-graphchi/golden/.gitkeep
git commit -m "feat(cpp-graphchi): scaffold, build wiring, stub main"
```

---

## Task 2: JavaRandom (java.util.Random)

**Files:**
- Create: `cpp-graphchi/java_random.hpp`, `cpp-graphchi/test_java_random_main.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Produces: `cpp_graphchi::JavaRandom` with `explicit JavaRandom(int64_t seed)`, `void set_seed(int64_t)`, `uint32_t next_bits(int)`, `int32_t next_int()`, `double next_double()`.

- [ ] **Step 1: Write the failing test `test_java_random_main.cpp`**

The C port committed `../c-graphchi/golden/java_random_seed42.txt` — 100 hex-float doubles from `new Random(42).nextDouble()`. Parse and compare.

```cpp
#include "java_random.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

int main() {
    const char* path = "../c-graphchi/golden/java_random_seed42.txt";
    std::FILE* f = std::fopen(path, "r");
    if (!f) { std::fprintf(stderr, "cannot open %s\n", path); return 2; }
    std::vector<double> golden;
    char line[64];
    while (std::fgets(line, sizeof(line), f)) {
        if (line[0] == '\n' || line[0] == '\0') continue;
        golden.push_back(std::strtod(line, nullptr));  // parses 0x1.xxxp-1 hex floats
    }
    std::fclose(f);
    if (golden.size() < 100) { std::fprintf(stderr, "golden too short: %zu\n", golden.size()); return 2; }

    cpp_graphchi::JavaRandom rng(42);
    for (size_t i = 0; i < golden.size(); i++) {
        double got = rng.next_double();
        if (got != golden[i]) {
            std::fprintf(stderr, "mismatch at %zu: got %a want %a\n", i, got, golden[i]);
            return 1;
        }
    }
    std::printf("java_random: %zu nextDouble() values bit-identical to Java\n", golden.size());
    return 0;
}
```

- [ ] **Step 2: Register the test and run to verify it fails**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
add_executable(cpp_graphchi_test_java_random test_java_random_main.cpp)
target_link_libraries(cpp_graphchi_test_java_random PRIVATE cpp_graphchi_headers)
target_compile_options(cpp_graphchi_test_java_random PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_java_random
         COMMAND cpp_graphchi_test_java_random
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_graphchi_java_random PROPERTIES LABELS "unit")
```
Run (from `benchmarks/`):
```bash
cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_java_random
```
Expected: FAIL to compile — `java_random.hpp` not found.

- [ ] **Step 3: Write `cpp-graphchi/java_random.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_JAVA_RANDOM_HPP
#define CPP_GRAPHCHI_JAVA_RANDOM_HPP

#include <cstdint>

namespace cpp_graphchi {

// Bit-identical re-implementation of java.util.Random (48-bit LCG).
// For a given seed, next_double() matches Java's new Random(seed).nextDouble().
class JavaRandom {
public:
    explicit JavaRandom(int64_t seed) { set_seed(seed); }

    void set_seed(int64_t seed) {
        state_ = (static_cast<uint64_t>(seed) ^ kMult) & kMask;
    }

    uint32_t next_bits(int bits) {  // bits in [1, 32]
        state_ = (state_ * kMult + kAdd) & kMask;
        return static_cast<uint32_t>(state_ >> (48 - bits));
    }

    int32_t next_int() { return static_cast<int32_t>(next_bits(32)); }

    double next_double() {
        const uint64_t hi = static_cast<uint64_t>(next_bits(26)) << 27;
        const uint64_t lo = static_cast<uint64_t>(next_bits(27));
        return static_cast<double>(hi | lo) / static_cast<double>(1ULL << 53);
    }

private:
    static constexpr uint64_t kMult = 0x5DEECE66DULL;
    static constexpr uint64_t kAdd  = 0xBULL;
    static constexpr uint64_t kMask = (1ULL << 48) - 1;
    uint64_t state_ = 0;
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 4: Build and run to verify it passes**

Run (from `benchmarks/`):
```bash
cmake --build build -j --target cpp_graphchi_test_java_random
ctest --test-dir build -R cpp_graphchi_java_random --output-on-failure
```
Expected: PASS — "100 nextDouble() values bit-identical to Java".

- [ ] **Step 5: Commit**

```bash
cd benchmarks && git add cpp-graphchi/java_random.hpp cpp-graphchi/test_java_random_main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): JavaRandom bit-identical to java.util.Random"
```

---

## Task 3: linalg wrappers over Eigen

**Files:**
- Create: `cpp-graphchi/linalg.hpp`, `cpp-graphchi/test_linalg_main.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `RealMatrix(int rows, int cols)` (zero-init), `double& operator()(int,int)`, `add_to_entry(int i,int j,double)`, `int rows()`, `int cols()`, `Eigen::MatrixXd& eigen()`, const overload.
  - `RealVector(int n)` (zero-init), `double operator[](int)`, `void add_to_entry(int i,double)`, `int size()`, `Eigen::VectorXd& eigen()`, const overload.
  - `CholeskyDecomposition(const RealMatrix&)`, `bool is_spd()`, `RealVector solve(const RealVector&)`.

- [ ] **Step 1: Write the failing test `test_linalg_main.cpp`**

Solve a known 2×2 SPD system: `A = [[4,1],[1,3]]`, `b = [1,2]` → `x = [1/11, 7/11]`.

```cpp
#include "linalg.hpp"
#include <cmath>
#include <cstdio>

int main() {
    using namespace cpp_graphchi;
    RealMatrix a(2, 2);
    a(0, 0) = 4; a(0, 1) = 1; a(1, 0) = 1; a(1, 1) = 3;
    RealVector b(2);
    b.add_to_entry(0, 1.0); b.add_to_entry(1, 2.0);

    CholeskyDecomposition chol(a);
    if (!chol.is_spd()) { std::fprintf(stderr, "expected SPD\n"); return 1; }
    RealVector x = chol.solve(b);

    const double x0 = 1.0 / 11.0, x1 = 7.0 / 11.0;
    if (std::fabs(x[0] - x0) > 1e-12 || std::fabs(x[1] - x1) > 1e-12) {
        std::fprintf(stderr, "solve wrong: [%.15g %.15g] want [%.15g %.15g]\n",
                     x[0], x[1], x0, x1);
        return 1;
    }
    // Non-SPD detection: [[1,2],[2,1]] is indefinite.
    RealMatrix ni(2, 2);
    ni(0, 0) = 1; ni(0, 1) = 2; ni(1, 0) = 2; ni(1, 1) = 1;
    CholeskyDecomposition c2(ni);
    if (c2.is_spd()) { std::fprintf(stderr, "indefinite matrix reported SPD\n"); return 1; }

    std::printf("linalg: SPD solve + non-SPD detection correct\n");
    return 0;
}
```

- [ ] **Step 2: Register the test and run to verify it fails**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
add_executable(cpp_graphchi_test_linalg test_linalg_main.cpp)
target_link_libraries(cpp_graphchi_test_linalg PRIVATE cpp_graphchi_headers)
target_compile_options(cpp_graphchi_test_linalg PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_linalg COMMAND cpp_graphchi_test_linalg)
set_tests_properties(cpp_graphchi_linalg PROPERTIES LABELS "unit")
```
Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_linalg`
Expected: FAIL — `linalg.hpp` not found.

- [ ] **Step 3: Write `cpp-graphchi/linalg.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_LINALG_HPP
#define CPP_GRAPHCHI_LINALG_HPP

// Thin idiomatic-C++ analogues of the Apache Commons Math types the Java
// benchmark uses per vertex update. Backed by Eigen DYNAMIC matrices
// (heap-allocated) so each per-update construction allocates like Java's
// new BlockRealMatrix / new ArrayRealVector — the churn the study measures.
// Never switch to fixed-size Eigen types: that would stack-allocate.
#include <Eigen/Dense>

namespace cpp_graphchi {

class RealVector {
public:
    explicit RealVector(int n) : v_(Eigen::VectorXd::Zero(n)) {}
    double operator[](int i) const { return v_(i); }
    void add_to_entry(int i, double val) { v_(i) += val; }
    int size() const { return static_cast<int>(v_.size()); }
    Eigen::VectorXd& eigen() { return v_; }
    const Eigen::VectorXd& eigen() const { return v_; }
private:
    Eigen::VectorXd v_;  // dynamic → heap
};

class RealMatrix {
public:
    RealMatrix(int rows, int cols) : m_(Eigen::MatrixXd::Zero(rows, cols)) {}
    double& operator()(int i, int j) { return m_(i, j); }
    double operator()(int i, int j) const { return m_(i, j); }
    void add_to_entry(int i, int j, double val) { m_(i, j) += val; }
    int rows() const { return static_cast<int>(m_.rows()); }
    int cols() const { return static_cast<int>(m_.cols()); }
    Eigen::MatrixXd& eigen() { return m_; }
    const Eigen::MatrixXd& eigen() const { return m_; }
private:
    Eigen::MatrixXd m_;  // dynamic → heap
};

// Analogue of CholeskyDecompositionImpl: LLT of an SPD matrix.
class CholeskyDecomposition {
public:
    explicit CholeskyDecomposition(const RealMatrix& a) : llt_(a.eigen()) {}
    bool is_spd() const { return llt_.info() == Eigen::Success; }
    RealVector solve(const RealVector& b) const {
        RealVector x(b.size());
        x.eigen() = llt_.solve(b.eigen());
        return x;
    }
private:
    Eigen::LLT<Eigen::MatrixXd> llt_;
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 4: Build and run to verify it passes**

Run: `cmake --build build -j --target cpp_graphchi_test_linalg && ctest --test-dir build -R cpp_graphchi_linalg --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
cd benchmarks && git add cpp-graphchi/linalg.hpp cpp-graphchi/test_linalg_main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): RealMatrix/RealVector/CholeskyDecomposition over Eigen"
```

---

## Task 4: ChiVertex + HugeDoubleMatrix data types

**Files:**
- Create: `cpp-graphchi/chi_vertex.hpp`, `cpp-graphchi/huge_double_matrix.hpp`, `cpp-graphchi/test_data_types_main.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `struct ChiEdge { int32_t neighbor; float weight; };`
  - `ChiVertex(int32_t id)`, `int32_t id()`, `void reserve(int32_t)`, `void add_edge(int32_t neighbor, float weight)`, `int32_t num_edges()`, `const ChiEdge& edge(int32_t)`.
  - `HugeDoubleMatrix(int32_t nrows, int32_t ncols)`, `void randomize(JavaRandom&)`, `double* row(int32_t)`, `const double* row(int32_t) const`, `int32_t num_rows()`, `int32_t num_cols()`.

- [ ] **Step 1: Write the failing test `test_data_types_main.cpp`**

`randomize` must fill **row-major** (vertex-major, dim-minor) so the sequence equals `JavaRandom(42).next_double()` calls in order — matching `c-graphchi`.

```cpp
#include "chi_vertex.hpp"
#include "huge_double_matrix.hpp"
#include "java_random.hpp"
#include <cstdio>

int main() {
    using namespace cpp_graphchi;

    // ChiVertex accumulates edges in insertion order.
    ChiVertex v(7);
    v.reserve(2);
    v.add_edge(3, 1.5f);
    v.add_edge(9, 2.5f);
    if (v.id() != 7 || v.num_edges() != 2) { std::fprintf(stderr, "vertex meta wrong\n"); return 1; }
    if (v.edge(0).neighbor != 3 || v.edge(1).neighbor != 9) { std::fprintf(stderr, "edge order wrong\n"); return 1; }

    // HugeDoubleMatrix.randomize == row-major JavaRandom sequence.
    HugeDoubleMatrix m(3, 4);   // 12 doubles
    JavaRandom rng(42);
    m.randomize(rng);
    JavaRandom check(42);
    for (int32_t r = 0; r < 3; r++) {
        const double* row = m.row(r);
        for (int32_t c = 0; c < 4; c++) {
            double want = check.next_double();
            if (row[c] != want) { std::fprintf(stderr, "randomize order wrong at (%d,%d)\n", r, c); return 1; }
        }
    }
    std::printf("data_types: ChiVertex + HugeDoubleMatrix randomize order correct\n");
    return 0;
}
```

- [ ] **Step 2: Register and run to verify it fails**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
add_executable(cpp_graphchi_test_data_types test_data_types_main.cpp)
target_link_libraries(cpp_graphchi_test_data_types PRIVATE cpp_graphchi_headers)
target_compile_options(cpp_graphchi_test_data_types PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_data_types COMMAND cpp_graphchi_test_data_types)
set_tests_properties(cpp_graphchi_data_types PROPERTIES LABELS "unit")
```
Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_data_types`
Expected: FAIL — headers not found.

- [ ] **Step 3: Write `cpp-graphchi/chi_vertex.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_CHI_VERTEX_HPP
#define CPP_GRAPHCHI_CHI_VERTEX_HPP

#include <cstdint>
#include <vector>

namespace cpp_graphchi {

// One incident edge: the neighbor vertex id and the rating weight.
// (Folds Java's ChiEdge + ChiPointer-into-edge-data into one value.)
struct ChiEdge {
    int32_t neighbor;
    float   weight;
};

// A vertex in the current sub-interval window. Its edge list is a per-vertex
// heap vector, constructed/destroyed each sub-interval — mirroring Java's
// per-interval new ChiVertex / ChiEdge[] churn.
class ChiVertex {
public:
    explicit ChiVertex(int32_t id) : id_(id) {}
    int32_t id() const { return id_; }
    void reserve(int32_t cap) { if (cap > 0) edges_.reserve(static_cast<size_t>(cap)); }
    void add_edge(int32_t neighbor, float weight) { edges_.push_back({neighbor, weight}); }
    int32_t num_edges() const { return static_cast<int32_t>(edges_.size()); }
    const ChiEdge& edge(int32_t i) const { return edges_[static_cast<size_t>(i)]; }
private:
    int32_t id_;
    std::vector<ChiEdge> edges_;
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 4: Write `cpp-graphchi/huge_double_matrix.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_HUGE_DOUBLE_MATRIX_HPP
#define CPP_GRAPHCHI_HUGE_DOUBLE_MATRIX_HPP

#include "java_random.hpp"
#include <cstdint>
#include <vector>

namespace cpp_graphchi {

// Dense row-major store of the latent factor vectors for all N vertices.
// Allocated once at startup (outside the timed region), like Java's
// HugeDoubleMatrix backing blocks.
class HugeDoubleMatrix {
public:
    HugeDoubleMatrix(int32_t nrows, int32_t ncols)
        : nrows_(nrows), ncols_(ncols),
          data_(static_cast<size_t>(nrows) * static_cast<size_t>(ncols)) {}

    // Fill row-major (vertex-major, dimension-minor) to match c-graphchi's
    // als_init_factors ordering, so seed=42 reproduces the same factors.
    void randomize(JavaRandom& rng) {
        for (double& x : data_) x = rng.next_double();
    }

    double* row(int32_t r) { return &data_[static_cast<size_t>(r) * ncols_]; }
    const double* row(int32_t r) const { return &data_[static_cast<size_t>(r) * ncols_]; }
    int32_t num_rows() const { return nrows_; }
    int32_t num_cols() const { return ncols_; }

private:
    int32_t nrows_;
    int32_t ncols_;
    std::vector<double> data_;
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 5: Build and run to verify it passes**

Run: `cmake --build build -j --target cpp_graphchi_test_data_types && ctest --test-dir build -R cpp_graphchi_data_types --output-on-failure`
Expected: PASS.

- [ ] **Step 6: Commit**

```bash
cd benchmarks && git add cpp-graphchi/chi_vertex.hpp cpp-graphchi/huge_double_matrix.hpp cpp-graphchi/test_data_types_main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): ChiVertex/ChiEdge + HugeDoubleMatrix factor store"
```

---

## Task 5: MemoryShard + VertexInterval (split CSR + src_range)

**Files:**
- Create: `cpp-graphchi/vertex_interval.hpp`, `cpp-graphchi/memory_shard.hpp`, `cpp-graphchi/memory_shard.cpp`, `cpp-graphchi/test_memory_shard_main.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `struct VertexInterval { int32_t vid_lo; int32_t vid_hi; };` (`vid_hi` exclusive)
  - `class MemoryShard`: ctor `MemoryShard(int32_t vid_lo, int32_t vid_hi)`; public `std::vector<int32_t> src, dst;`, `std::vector<float> weight;`; `void alloc_arrays(int64_t num_edges)`; `void build_src_offsets()`; `void src_range(int32_t src_lo, int32_t src_hi, int64_t& first, int64_t& last) const`; `int64_t num_edges() const`; `int32_t vid_lo() const`, `int32_t vid_hi() const`.
- Creates the `cpp_graphchi_core` static library.

- [ ] **Step 1: Write the failing test `test_memory_shard_main.cpp`** (ports `c-graphchi/test_shard_main.c`)

```cpp
#include "memory_shard.hpp"
#include <cstdio>

int main() {
    using namespace cpp_graphchi;
    MemoryShard s(0, 100);
    s.alloc_arrays(8);
    const int32_t src[8] = {2, 2, 3, 5, 5, 5, 7, 9};
    const int32_t dst[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    const float   w  [8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (int i = 0; i < 8; i++) { s.src[i] = src[i]; s.dst[i] = dst[i]; s.weight[i] = w[i]; }
    s.build_src_offsets();

    int64_t f, l;
    struct Case { int32_t lo, hi; int64_t ef, el; };
    const Case cases[] = {
        {2, 3, 0, 2}, {5, 6, 3, 6}, {4, 6, 3, 6},
        {0, 2, 0, 0}, {10, 20, 0, 0}, {0, 100, 0, 8},
    };
    for (const auto& c : cases) {
        s.src_range(c.lo, c.hi, f, l);
        if (f != c.ef || l != c.el) {
            std::fprintf(stderr, "range[%d,%d) = [%lld,%lld) want [%lld,%lld)\n",
                         c.lo, c.hi, (long long)f, (long long)l, (long long)c.ef, (long long)c.el);
            return 1;
        }
    }
    std::printf("memory_shard: src_range correct on 8-edge fixture\n");
    return 0;
}
```

- [ ] **Step 2: Register the core lib + test; run to verify it fails**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
# Core library (grows as later tasks add sources).
add_library(cpp_graphchi_core STATIC memory_shard.cpp)
target_link_libraries(cpp_graphchi_core PUBLIC cpp_graphchi_headers ZLIB::ZLIB)
target_compile_options(cpp_graphchi_core PRIVATE ${CPP_GRAPHCHI_WARNINGS})
target_link_libraries(cpp_graphchi PRIVATE cpp_graphchi_core)

add_executable(cpp_graphchi_test_memory_shard test_memory_shard_main.cpp)
target_link_libraries(cpp_graphchi_test_memory_shard PRIVATE cpp_graphchi_core)
target_compile_options(cpp_graphchi_test_memory_shard PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_memory_shard COMMAND cpp_graphchi_test_memory_shard)
set_tests_properties(cpp_graphchi_memory_shard PROPERTIES LABELS "unit")
```
Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_memory_shard`
Expected: FAIL — `memory_shard.hpp` not found.

- [ ] **Step 3: Write `cpp-graphchi/vertex_interval.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_VERTEX_INTERVAL_HPP
#define CPP_GRAPHCHI_VERTEX_INTERVAL_HPP

#include <cstdint>

namespace cpp_graphchi {

// A half-open contiguous range of vertex ids [vid_lo, vid_hi) owned by a shard.
struct VertexInterval {
    int32_t vid_lo;
    int32_t vid_hi;  // exclusive
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 4: Write `cpp-graphchi/memory_shard.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_MEMORY_SHARD_HPP
#define CPP_GRAPHCHI_MEMORY_SHARD_HPP

#include "vertex_interval.hpp"
#include <cstdint>
#include <vector>

namespace cpp_graphchi {

// One memory shard: edges whose destination lies in [vid_lo, vid_hi), held as
// split (src, dst, weight) arrays plus a CSR-style src_offsets index for
// range queries by source vertex. Mirrors c-graphchi's Shard.
class MemoryShard {
public:
    MemoryShard(int32_t vid_lo, int32_t vid_hi)
        : interval_{vid_lo, vid_hi} {}

    // Public split arrays — filled by the loader (Task 6).
    std::vector<int32_t> src;
    std::vector<int32_t> dst;
    std::vector<float>   weight;

    void alloc_arrays(int64_t num_edges) {
        src.assign(static_cast<size_t>(num_edges), 0);
        dst.assign(static_cast<size_t>(num_edges), 0);
        weight.assign(static_cast<size_t>(num_edges), 0.0f);
    }

    // Build src_offsets so src_range() can binary-search by source vertex.
    // Assumes edges are ordered by ascending src (as the loader emits them).
    void build_src_offsets();

    // Half-open edge index range [first, last) whose src is in [src_lo, src_hi).
    void src_range(int32_t src_lo, int32_t src_hi, int64_t& first, int64_t& last) const;

    int64_t num_edges() const { return static_cast<int64_t>(src.size()); }
    int32_t vid_lo() const { return interval_.vid_lo; }
    int32_t vid_hi() const { return interval_.vid_hi; }
    const VertexInterval& interval() const { return interval_; }

private:
    VertexInterval interval_;
    int32_t src_min_ = 0;
    int32_t src_max_ = -1;
    std::vector<int64_t> src_offsets_;  // size (src_max_ - src_min_ + 2)
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 5: Write `cpp-graphchi/memory_shard.cpp`**

```cpp
#include "memory_shard.hpp"
#include <algorithm>

namespace cpp_graphchi {

void MemoryShard::build_src_offsets() {
    const int64_t n = num_edges();
    if (n == 0) { src_min_ = 0; src_max_ = -1; src_offsets_.clear(); return; }
    src_min_ = src[0];
    src_max_ = src[static_cast<size_t>(n) - 1];
    const int64_t range = static_cast<int64_t>(src_max_) - src_min_ + 1;
    // src_offsets_[k] = index of first edge with src == src_min_ + k;
    // final entry = n (sentinel).
    src_offsets_.assign(static_cast<size_t>(range + 1), n);
    int64_t e = 0;
    for (int64_t k = 0; k < range; k++) {
        const int32_t want = src_min_ + static_cast<int32_t>(k);
        while (e < n && src[static_cast<size_t>(e)] < want) e++;
        src_offsets_[static_cast<size_t>(k)] = e;
    }
    src_offsets_[static_cast<size_t>(range)] = n;
}

void MemoryShard::src_range(int32_t src_lo, int32_t src_hi,
                            int64_t& first, int64_t& last) const {
    const int64_t n = num_edges();
    if (n == 0 || src_hi <= src_min_ || src_lo > src_max_) { first = 0; last = 0; return; }
    const int32_t lo = std::max(src_lo, src_min_);
    const int32_t hi = std::min(src_hi, static_cast<int32_t>(src_max_ + 1));  // exclusive
    first = src_offsets_[static_cast<size_t>(lo - src_min_)];
    last  = src_offsets_[static_cast<size_t>(hi - src_min_)];
}

}  // namespace cpp_graphchi
```

- [ ] **Step 6: Build and run to verify it passes**

Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_memory_shard && ctest --test-dir build -R cpp_graphchi_memory_shard --output-on-failure`
Expected: PASS.

- [ ] **Step 7: Commit**

```bash
cd benchmarks && git add cpp-graphchi/vertex_interval.hpp cpp-graphchi/memory_shard.hpp cpp-graphchi/memory_shard.cpp cpp-graphchi/test_memory_shard_main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): MemoryShard split-CSR + src_range, VertexInterval"
```

---

## Task 6: shard_loader (pre-sharded binary reader, zlib)

**Files:**
- Create: `cpp-graphchi/shard_loader.hpp`, `cpp-graphchi/shard_loader.cpp`, `cpp-graphchi/test_shard_loader_main.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `struct LoadedGraph { std::vector<MemoryShard> shards; int32_t NL; int32_t NR; int32_t num_vertices; int64_t total_edges; };`
  - `LoadedGraph load_pre_sharded(const std::string& base, int nshards);` (throws `std::runtime_error` on failure)

- [ ] **Step 1: Write the failing integration test `test_shard_loader_main.cpp`**

Loads DaCapo's real `small` pre-sharded data; **skips (exit 77 = CTest SKIP) if data is absent.** Known values for `netflix_mm_10K`: NL=9789, NR=8, total_edges=10000, num_vertices=9797.

```cpp
#include "shard_loader.hpp"
#include <sys/stat.h>
#include <cstdio>

static bool exists(const char* p) { struct stat st; return ::stat(p, &st) == 0; }

int main() {
    using namespace cpp_graphchi;
    const std::string base = "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K";
    const std::string probe = base + ".2.intervalsjava";
    if (!exists(probe.c_str())) {
        std::fprintf(stderr, "SKIP: DaCapo graphchi data not present (%s)\n", probe.c_str());
        return 77;  // CTest SKIP_RETURN_CODE
    }
    LoadedGraph g = load_pre_sharded(base, 2);
    if (g.NL != 9789 || g.NR != 8) { std::fprintf(stderr, "NL/NR = %d/%d want 9789/8\n", g.NL, g.NR); return 1; }
    if (g.total_edges != 10000) { std::fprintf(stderr, "edges = %lld want 10000\n", (long long)g.total_edges); return 1; }
    if (g.num_vertices != 9797) { std::fprintf(stderr, "num_vertices = %d want 9797\n", g.num_vertices); return 1; }
    if (g.shards.size() != 2) { std::fprintf(stderr, "shards = %zu want 2\n", g.shards.size()); return 1; }
    int64_t sum = 0; for (const auto& s : g.shards) sum += s.num_edges();
    if (sum != 10000) { std::fprintf(stderr, "shard edge sum = %lld want 10000\n", (long long)sum); return 1; }
    std::printf("shard_loader: netflix_mm_10K NL=%d NR=%d edges=%lld OK\n",
                g.NL, g.NR, (long long)g.total_edges);
    return 0;
}
```

- [ ] **Step 2: Register test with SKIP code; run to verify it fails**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
target_sources(cpp_graphchi_core PRIVATE shard_loader.cpp)

add_executable(cpp_graphchi_test_shard_loader test_shard_loader_main.cpp)
target_link_libraries(cpp_graphchi_test_shard_loader PRIVATE cpp_graphchi_core)
target_compile_options(cpp_graphchi_test_shard_loader PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_shard_loader
         COMMAND cpp_graphchi_test_shard_loader
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_graphchi_shard_loader PROPERTIES
    LABELS "integration" SKIP_RETURN_CODE 77)
```
Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_shard_loader`
Expected: FAIL — `shard_loader.hpp` not found.

- [ ] **Step 3: Write `cpp-graphchi/shard_loader.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_SHARD_LOADER_HPP
#define CPP_GRAPHCHI_SHARD_LOADER_HPP

#include "memory_shard.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace cpp_graphchi {

struct LoadedGraph {
    std::vector<MemoryShard> shards;
    int32_t NL = 0;            // number of left (row) vertices
    int32_t NR = 0;            // number of right (column) vertices
    int32_t num_vertices = 0;  // last_vid[nshards-1] + 1
    int64_t total_edges = 0;
};

// Load GraphChi-Java's pre-sharded binary representation. `base` is the path
// prefix, e.g. "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K".
// Runs OUTSIDE the timed region. Throws std::runtime_error on failure.
LoadedGraph load_pre_sharded(const std::string& base, int nshards);

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 4: Write `cpp-graphchi/shard_loader.cpp`**

Idiomatic C++ RAII port of `c-graphchi/chi_binary.c` (`.matrixinfo` → `.intervalsjava` → per-shard `.size`, zlib `.e4B` blockdir, `.adj` varint parse).

```cpp
#include "shard_loader.hpp"

#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>

namespace cpp_graphchi {
namespace {

// RAII file read into a byte buffer.
std::vector<uint8_t> read_file_bytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot open " + path);
    const std::streamsize sz = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> buf(static_cast<size_t>(sz < 0 ? 0 : sz));
    if (sz > 0 && !f.read(reinterpret_cast<char*>(buf.data()), sz))
        throw std::runtime_error("short read on " + path);
    return buf;
}

int64_t read_text_int(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    int64_t v = 0;
    f >> v;
    if (!f) throw std::runtime_error("bad integer in " + path);
    return v;
}

// One last-vid (inclusive) per shard line.
std::vector<int32_t> read_intervals(const std::string& path, int nshards) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<int32_t> last;
    std::string line;
    while (last.size() < static_cast<size_t>(nshards) && std::getline(f, line)) {
        if (line.empty()) continue;
        last.push_back(static_cast<int32_t>(std::stol(line)));
    }
    if (static_cast<int>(last.size()) != nshards)
        throw std::runtime_error("intervalsjava entry count != nshards: " + path);
    return last;
}

// Concatenate all zlib blocks "0","1",... in blockdir into one flat buffer.
std::vector<uint8_t> read_edata_blockdir(const std::string& blockdir) {
    { DIR* d = ::opendir(blockdir.c_str()); if (!d) throw std::runtime_error("no blockdir " + blockdir); ::closedir(d); }
    std::vector<uint8_t> out;
    for (int block_idx = 0; ; block_idx++) {
        const std::string path = blockdir + "/" + std::to_string(block_idx);
        struct stat st;
        if (::stat(path.c_str(), &st) != 0) break;  // no more blocks
        const std::vector<uint8_t> comp = read_file_bytes(path);
        size_t dcap = 4 * 1024 * 1024;  // GraphChi 4MB block constant
        for (;;) {
            std::vector<uint8_t> dbuf(dcap);
            uLongf dlen = static_cast<uLongf>(dcap);
            const int rc = ::uncompress(dbuf.data(), &dlen, comp.data(),
                                        static_cast<uLong>(comp.size()));
            if (rc == Z_OK) { out.insert(out.end(), dbuf.begin(), dbuf.begin() + dlen); break; }
            if (rc == Z_BUF_ERROR && dcap < 64u * 1024 * 1024) { dcap *= 2; continue; }
            throw std::runtime_error("uncompress failed for " + path);
        }
    }
    return out;
}

int32_t le32(const uint8_t* p) {
    return static_cast<int32_t>(static_cast<uint32_t>(p[0]) |
        (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
        (static_cast<uint32_t>(p[3]) << 24));
}

// Parse a shard's varint .adj file into (src, dst) pairs, in edge-data order.
void parse_adj(const std::vector<uint8_t>& adj, std::vector<int32_t>& out_src,
               std::vector<int32_t>& out_dst, int64_t expected_edges) {
    size_t off = 0;
    int32_t vid = 0;
    int64_t i = 0;
    const size_t n = adj.size();
    while (off < n) {
        uint32_t count = adj[off++];
        if (count == 0) {                       // run of empty source vertices
            if (off >= n) break;
            const uint32_t skip = adj[off++];
            vid += 1 + static_cast<int32_t>(skip);
            continue;
        }
        if (count == 255) {                     // extended 32-bit count
            if (off + 4 > n) throw std::runtime_error("adj truncated (count)");
            count = static_cast<uint32_t>(le32(&adj[off])); off += 4;
        }
        for (uint32_t k = 0; k < count; k++) {
            if (off + 4 > n) throw std::runtime_error("adj truncated (dst)");
            if (i >= expected_edges) throw std::runtime_error("adj produced too many edges");
            out_src[static_cast<size_t>(i)] = vid;
            out_dst[static_cast<size_t>(i)] = le32(&adj[off]);
            off += 4; i++;
        }
        vid++;
    }
    if (i != expected_edges) throw std::runtime_error("adj edge count mismatch");
}

}  // namespace

LoadedGraph load_pre_sharded(const std::string& base, int nshards) {
    LoadedGraph g;

    // .matrixinfo: "NL NR NNZ"
    {
        const std::vector<uint8_t> mi = read_file_bytes(base + ".matrixinfo");
        std::istringstream is(std::string(mi.begin(), mi.end()));
        long long nr = 0, nc = 0, nz = 0;
        if (!(is >> nr >> nc >> nz)) throw std::runtime_error("bad matrixinfo");
        g.NL = static_cast<int32_t>(nr);
        g.NR = static_cast<int32_t>(nc);
    }

    const std::vector<int32_t> last_vid =
        read_intervals(base + "." + std::to_string(nshards) + ".intervalsjava", nshards);

    for (int k = 0; k < nshards; k++) {
        const int32_t vid_lo = (k == 0) ? 0 : last_vid[static_cast<size_t>(k) - 1] + 1;
        const int32_t vid_hi = last_vid[static_cast<size_t>(k)] + 1;  // exclusive
        MemoryShard shard(vid_lo, vid_hi);

        const std::string sfx = std::to_string(k) + "_" + std::to_string(nshards);
        const int64_t edata_bytes = read_text_int(base + ".edata_java.e4B." + sfx + ".size");
        const int64_t num_edges = edata_bytes / 4;

        const std::vector<uint8_t> edata =
            read_edata_blockdir(base + ".edata_java.e4B." + sfx + ".Z._blockdir_4194304");
        if (static_cast<int64_t>(edata.size()) != edata_bytes)
            throw std::runtime_error("edata size mismatch for shard " + std::to_string(k));

        const std::vector<uint8_t> adj = read_file_bytes(base + ".edata_java." + sfx + ".adj");

        shard.alloc_arrays(num_edges);
        parse_adj(adj, shard.src, shard.dst, num_edges);
        for (int64_t i = 0; i < num_edges; i++) {
            float w;
            std::memcpy(&w, edata.data() + i * 4, 4);  // little-endian float
            shard.weight[static_cast<size_t>(i)] = w;
        }
        shard.build_src_offsets();
        g.total_edges += num_edges;
        g.shards.push_back(std::move(shard));
    }

    g.num_vertices = last_vid[static_cast<size_t>(nshards) - 1] + 1;
    return g;
}

}  // namespace cpp_graphchi
```

- [ ] **Step 5: Build and run**

Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_shard_loader && ctest --test-dir build -R cpp_graphchi_shard_loader --output-on-failure`
Expected: PASS if DaCapo data present; otherwise CTest reports **Skipped** (exit 77). Both outcomes are acceptable — the loader compiles and links cleanly either way.

- [ ] **Step 6: Commit**

```bash
cd benchmarks && git add cpp-graphchi/shard_loader.hpp cpp-graphchi/shard_loader.cpp cpp-graphchi/test_shard_loader_main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): pre-sharded binary loader (RAII + zlib)"
```

---

## Task 7: ALSMatrixFactorization (per-vertex update + RMSE)

**Files:**
- Create: `cpp-graphchi/graph_chi_context.hpp`, `cpp-graphchi/als_matrix_factorization.hpp`, `cpp-graphchi/als_matrix_factorization.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`
- Test: added in Task 8 (engine + ALS tested together on a synthetic graph)

**Interfaces:**
- Produces:
  - `struct GraphChiContext { int iteration = 0; int num_iterations = 5; bool measure = false; bool is_last_iteration() const; };`
  - `class ALSMatrixFactorization`: `static constexpr int kD = 20;`, `static constexpr double kLambda = 0.065;`, `static constexpr int kNiters = 5;`; ctor `ALSMatrixFactorization(HugeDoubleMatrix& factors)`; `void begin_iteration()`; `void update(const ChiVertex&, const GraphChiContext&)`; `double rmse() const`; `int64_t npd_count() const`.

- [ ] **Step 1: Write `cpp-graphchi/graph_chi_context.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_GRAPH_CHI_CONTEXT_HPP
#define CPP_GRAPHCHI_GRAPH_CHI_CONTEXT_HPP

namespace cpp_graphchi {

// Per-iteration context handed to the program's update(). `measure` requests
// RMSE accumulation (true on the last iteration, or every iteration in
// --dump-rmse mode).
struct GraphChiContext {
    int  iteration = 0;
    int  num_iterations = 5;
    bool measure = false;
    bool is_last_iteration() const { return iteration == num_iterations - 1; }
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 2: Write `cpp-graphchi/als_matrix_factorization.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_ALS_MATRIX_FACTORIZATION_HPP
#define CPP_GRAPHCHI_ALS_MATRIX_FACTORIZATION_HPP

#include "chi_vertex.hpp"
#include "graph_chi_context.hpp"
#include "huge_double_matrix.hpp"
#include <cstdint>

namespace cpp_graphchi {

// The DaCapo ALS app: for each vertex, solve a D-dim ridge-regularized least
// squares against its neighbors' current factors via a Cholesky decomposition.
class ALSMatrixFactorization {
public:
    static constexpr int    kD      = 20;
    static constexpr double kLambda = 0.065;
    static constexpr int    kNiters = 5;

    explicit ALSMatrixFactorization(HugeDoubleMatrix& factors) : factors_(factors) {}

    void begin_iteration() { rmse_sq_ = 0.0; edges_seen_ = 0; }
    void update(const ChiVertex& v, const GraphChiContext& ctx);
    double rmse() const;
    int64_t npd_count() const { return npd_count_; }

private:
    HugeDoubleMatrix& factors_;
    double  rmse_sq_    = 0.0;
    int64_t edges_seen_ = 0;
    int64_t npd_count_  = 0;
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 3: Write `cpp-graphchi/als_matrix_factorization.cpp`**

Numerically mirrors `c-graphchi/als.c` `als_update` (same accumulation order → same doubles; only the Cholesky backend differs, Eigen LLT vs the C vendored solve).

```cpp
#include "als_matrix_factorization.hpp"
#include "linalg.hpp"
#include <cmath>

namespace cpp_graphchi {

void ALSMatrixFactorization::update(const ChiVertex& v, const GraphChiContext& ctx) {
    const int e_count = v.num_edges();
    if (e_count == 0) return;

    // Per-update heap workspaces (Eigen dynamic → mirrors Java's
    // new BlockRealMatrix(D,D) + new ArrayRealVector(D)).
    RealMatrix XtX(kD, kD);
    RealVector Xty(kD);

    for (int e = 0; e < e_count; e++) {
        const ChiEdge& edge = v.edge(e);
        const double* neigh = factors_.row(edge.neighbor);
        const float rating = edge.weight;
        for (int i = 0; i < kD; i++) {
            const double ni = neigh[i];
            for (int j = 0; j < kD; j++) XtX.add_to_entry(i, j, ni * neigh[j]);
            Xty.add_to_entry(i, static_cast<double>(rating) * ni);
        }
    }

    const double reg = kLambda * static_cast<double>(e_count);
    for (int i = 0; i < kD; i++) XtX.add_to_entry(i, i, reg);

    CholeskyDecomposition chol(XtX);
    if (chol.is_spd()) {
        const RealVector x = chol.solve(Xty);
        double* dst = factors_.row(v.id());
        for (int i = 0; i < kD; i++) dst[i] = x[i];
    } else {
        npd_count_++;
    }

    if (ctx.measure) {
        const double* uf = factors_.row(v.id());
        for (int e = 0; e < e_count; e++) {
            const ChiEdge& edge = v.edge(e);
            const double* nf = factors_.row(edge.neighbor);
            double pred = 0.0;
            for (int i = 0; i < kD; i++) pred += uf[i] * nf[i];
            const double err = pred - static_cast<double>(edge.weight);
            rmse_sq_ += err * err;
            edges_seen_++;
        }
    }
}

double ALSMatrixFactorization::rmse() const {
    return edges_seen_ ? std::sqrt(rmse_sq_ / static_cast<double>(edges_seen_)) : 0.0;
}

}  // namespace cpp_graphchi
```

- [ ] **Step 4: Add source to core lib; build**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
target_sources(cpp_graphchi_core PRIVATE als_matrix_factorization.cpp)
```
Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_core`
Expected: compiles cleanly (no test yet — exercised in Task 8).

- [ ] **Step 5: Commit**

```bash
cd benchmarks && git add cpp-graphchi/graph_chi_context.hpp cpp-graphchi/als_matrix_factorization.hpp cpp-graphchi/als_matrix_factorization.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): ALSMatrixFactorization update + RMSE"
```

---

## Task 8: GraphChiEngine (single-threaded sliding window) + end-to-end kernel test

**Files:**
- Create: `cpp-graphchi/graph_chi_engine.hpp`, `cpp-graphchi/graph_chi_engine.cpp`, `cpp-graphchi/test_engine_als_main.cpp`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `struct EngineConfig { int num_iterations = ALSMatrixFactorization::kNiters; int64_t target_subinterval_edges = 1000000; };`
  - `class GraphChiEngine`: ctor `GraphChiEngine(std::vector<MemoryShard>& shards, EngineConfig cfg)`; `void run_iteration(ALSMatrixFactorization& program, const GraphChiContext& ctx)` — one full sweep over all sub-intervals in ascending order.

- [ ] **Step 1: Write the failing test `test_engine_als_main.cpp`**

Build a tiny bipartite graph in-memory (no data files), run 5 iterations, assert RMSE decreases and stays finite. Left vertices 0..2, right vertices 3..5, ratings on a single shard (all dst in [0,6)).

```cpp
#include "als_matrix_factorization.hpp"
#include "graph_chi_engine.hpp"
#include "huge_double_matrix.hpp"
#include "java_random.hpp"
#include "memory_shard.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    using namespace cpp_graphchi;

    // Single shard covering vids [0,6): edges (src=right movie, dst=left user).
    // 3 users (0,1,2) x 3 movies (3,4,5), 9 ratings.
    MemoryShard s(0, 6);
    s.alloc_arrays(9);
    int64_t e = 0;
    for (int32_t user = 0; user < 3; user++)
        for (int32_t movie = 3; movie < 6; movie++) {
            s.src[e] = movie; s.dst[e] = user;
            s.weight[e] = static_cast<float>(1 + ((user + movie) % 5));
            e++;
        }
    // Re-sort by ascending src for src_offsets correctness.
    // (Here src=movie already ascends within each user block? No — rebuild simply.)
    // Rebuild edges grouped by ascending src:
    std::vector<int32_t> src, dst; std::vector<float> w;
    for (int32_t movie = 3; movie < 6; movie++)
        for (int32_t user = 0; user < 3; user++) {
            src.push_back(movie); dst.push_back(user);
            w.push_back(static_cast<float>(1 + ((user + movie) % 5)));
        }
    s.src = src; s.dst = dst; s.weight = w;
    s.build_src_offsets();

    std::vector<MemoryShard> shards;
    shards.push_back(std::move(s));

    HugeDoubleMatrix factors(6, ALSMatrixFactorization::kD);
    JavaRandom rng(42);
    factors.randomize(rng);

    ALSMatrixFactorization program(factors);
    EngineConfig cfg;  // 5 iters
    GraphChiEngine engine(shards, cfg);

    std::vector<double> rmses;
    for (int it = 0; it < cfg.num_iterations; it++) {
        GraphChiContext ctx{it, cfg.num_iterations, /*measure=*/true};
        program.begin_iteration();
        engine.run_iteration(program, ctx);
        rmses.push_back(program.rmse());
    }

    for (double r : rmses)
        if (!std::isfinite(r)) { std::fprintf(stderr, "non-finite RMSE\n"); return 1; }
    if (!(rmses.back() < rmses.front())) {
        std::fprintf(stderr, "RMSE did not decrease: first=%.6g last=%.6g\n", rmses.front(), rmses.back());
        return 1;
    }
    std::printf("engine_als: 5-iter ALS on tiny graph, RMSE %.4g -> %.4g\n", rmses.front(), rmses.back());
    return 0;
}
```

- [ ] **Step 2: Register test; run to verify it fails**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
target_sources(cpp_graphchi_core PRIVATE graph_chi_engine.cpp)

add_executable(cpp_graphchi_test_engine_als test_engine_als_main.cpp)
target_link_libraries(cpp_graphchi_test_engine_als PRIVATE cpp_graphchi_core)
target_compile_options(cpp_graphchi_test_engine_als PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_engine_als COMMAND cpp_graphchi_test_engine_als)
set_tests_properties(cpp_graphchi_engine_als PROPERTIES LABELS "unit")
```
Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_engine_als`
Expected: FAIL — `graph_chi_engine.hpp` not found.

- [ ] **Step 3: Write `cpp-graphchi/graph_chi_engine.hpp`**

```cpp
#ifndef CPP_GRAPHCHI_GRAPH_CHI_ENGINE_HPP
#define CPP_GRAPHCHI_GRAPH_CHI_ENGINE_HPP

#include "als_matrix_factorization.hpp"
#include "chi_vertex.hpp"
#include "graph_chi_context.hpp"
#include "memory_shard.hpp"
#include <cstdint>
#include <vector>

namespace cpp_graphchi {

struct EngineConfig {
    int     num_iterations = ALSMatrixFactorization::kNiters;
    int64_t target_subinterval_edges = 1000000;
};

// Single-threaded sliding-window engine. Splits each shard into sub-intervals
// by edge budget (once, in the constructor), then run_iteration() sweeps all
// sub-intervals in order, materializing a ChiVertex window per sub-interval
// and calling program.update() on each vertex in ascending id order.
class GraphChiEngine {
public:
    GraphChiEngine(std::vector<MemoryShard>& shards, EngineConfig cfg);
    void run_iteration(ALSMatrixFactorization& program, const GraphChiContext& ctx);

private:
    struct SubInterval { int shard; int32_t vid_lo; int32_t vid_hi; };

    std::vector<ChiVertex> load_window(int shard, int32_t vid_lo, int32_t vid_hi) const;

    std::vector<MemoryShard>& shards_;
    EngineConfig cfg_;
    std::vector<SubInterval> subintervals_;
};

}  // namespace cpp_graphchi
#endif
```

- [ ] **Step 4: Write `cpp-graphchi/graph_chi_engine.cpp`**

Ports `c-graphchi/engine.c` (`compute_subintervals` + `load_window`) minus threading/prefetch.

```cpp
#include "graph_chi_engine.hpp"
#include <vector>

namespace cpp_graphchi {
namespace {

// Split [vid_lo, vid_hi) into sub-intervals of ~target destination-edges each.
std::vector<std::pair<int32_t, int32_t>>
compute_subintervals(const MemoryShard& home, int32_t vid_lo, int32_t vid_hi, int64_t target) {
    std::vector<std::pair<int32_t, int32_t>> out;
    if (target <= 0 || home.num_edges() == 0) { out.emplace_back(vid_lo, vid_hi); return out; }
    const int span = vid_hi - vid_lo;
    std::vector<int64_t> count(static_cast<size_t>(span), 0);
    for (int64_t e = 0; e < home.num_edges(); e++) {
        const int32_t d = home.dst[static_cast<size_t>(e)];
        if (d >= vid_lo && d < vid_hi) count[static_cast<size_t>(d - vid_lo)]++;
    }
    int32_t cur_lo = vid_lo;
    int64_t running = 0;
    for (int i = 0; i < span; i++) {
        running += count[static_cast<size_t>(i)];
        if (running >= target) {
            out.emplace_back(cur_lo, vid_lo + i + 1);
            cur_lo = vid_lo + i + 1;
            running = 0;
        }
    }
    out.emplace_back(cur_lo, vid_hi);
    return out;
}

}  // namespace

GraphChiEngine::GraphChiEngine(std::vector<MemoryShard>& shards, EngineConfig cfg)
    : shards_(shards), cfg_(cfg) {
    const int64_t target = cfg_.target_subinterval_edges > 0
                               ? cfg_.target_subinterval_edges : 1000000;
    for (int k = 0; k < static_cast<int>(shards_.size()); k++) {
        const int32_t lo = shards_[static_cast<size_t>(k)].vid_lo();
        const int32_t hi = shards_[static_cast<size_t>(k)].vid_hi();
        if (hi <= lo) continue;
        for (const auto& sub : compute_subintervals(shards_[static_cast<size_t>(k)], lo, hi, target))
            subintervals_.push_back({k, sub.first, sub.second});
    }
}

std::vector<ChiVertex>
GraphChiEngine::load_window(int interval, int32_t vid_lo, int32_t vid_hi) const {
    const int32_t span = vid_hi - vid_lo;
    std::vector<ChiVertex> vs;
    vs.reserve(static_cast<size_t>(span));
    for (int32_t i = 0; i < span; i++) vs.emplace_back(vid_lo + i);

    std::vector<int32_t> cap(static_cast<size_t>(span), 0);
    const MemoryShard& home = shards_[static_cast<size_t>(interval)];
    for (int64_t e = 0; e < home.num_edges(); e++) {
        const int32_t v = home.dst[static_cast<size_t>(e)];
        if (v >= vid_lo && v < vid_hi) cap[static_cast<size_t>(v - vid_lo)]++;
    }
    for (int k = 0; k < static_cast<int>(shards_.size()); k++) {
        if (k == interval) continue;
        int64_t f, l; shards_[static_cast<size_t>(k)].src_range(vid_lo, vid_hi, f, l);
        for (int64_t e = f; e < l; e++) {
            const int32_t v = shards_[static_cast<size_t>(k)].src[static_cast<size_t>(e)];
            if (v >= vid_lo && v < vid_hi) cap[static_cast<size_t>(v - vid_lo)]++;
        }
    }
    for (int32_t i = 0; i < span; i++) vs[static_cast<size_t>(i)].reserve(cap[static_cast<size_t>(i)]);

    // Fill: home shard first (neighbor=src), then cross-shard (neighbor=dst).
    // Order matches c-graphchi so XtX accumulation is identical.
    for (int64_t e = 0; e < home.num_edges(); e++) {
        const int32_t dst_v = home.dst[static_cast<size_t>(e)];
        if (dst_v >= vid_lo && dst_v < vid_hi)
            vs[static_cast<size_t>(dst_v - vid_lo)].add_edge(
                home.src[static_cast<size_t>(e)], home.weight[static_cast<size_t>(e)]);
    }
    for (int k = 0; k < static_cast<int>(shards_.size()); k++) {
        if (k == interval) continue;
        const MemoryShard& sh = shards_[static_cast<size_t>(k)];
        int64_t f, l; sh.src_range(vid_lo, vid_hi, f, l);
        for (int64_t e = f; e < l; e++) {
            const int32_t src_v = sh.src[static_cast<size_t>(e)];
            if (src_v >= vid_lo && src_v < vid_hi)
                vs[static_cast<size_t>(src_v - vid_lo)].add_edge(
                    sh.dst[static_cast<size_t>(e)], sh.weight[static_cast<size_t>(e)]);
        }
    }
    return vs;
}

void GraphChiEngine::run_iteration(ALSMatrixFactorization& program, const GraphChiContext& ctx) {
    for (const auto& sub : subintervals_) {
        std::vector<ChiVertex> window = load_window(sub.shard, sub.vid_lo, sub.vid_hi);
        for (auto& v : window) program.update(v, ctx);
        // window (and its per-vertex edge vectors) freed here — per-sub-interval churn.
    }
}

}  // namespace cpp_graphchi
```

- [ ] **Step 5: Build and run to verify it passes**

Run: `cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi_test_engine_als && ctest --test-dir build -R cpp_graphchi_engine_als --output-on-failure`
Expected: PASS — RMSE decreases over 5 iterations.

- [ ] **Step 6: Commit**

```bash
cd benchmarks && git add cpp-graphchi/graph_chi_engine.hpp cpp-graphchi/graph_chi_engine.cpp cpp-graphchi/test_engine_als_main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): single-threaded GraphChiEngine sliding window"
```

---

## Task 9: main.cpp — CLI, orchestration, DaCapo stdout, alloc/RMSE/factor output

**Files:**
- Modify: `cpp-graphchi/main.cpp` (replace the stub), `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Consumes: `load_pre_sharded`, `HugeDoubleMatrix`, `JavaRandom`, `ALSMatrixFactorization`, `GraphChiEngine`, `EngineConfig`, `GraphChiContext`; `cpp-common` `alloc_track.hpp` (`track_allocs`, `print_alloc_stats`) and `mallinfo_check.hpp` (`print_t1_t3_agreement` — confirm exact name in `cpp-common/mallinfo_check.hpp`).
- Produces: `cpp_graphchi` executable honoring `-s`, `-t`, `-n`, `--seed`, `--alloc-stats`, `--dump-rmse`, `--write-factors`, `--dataset`, `--nshards`, `-h`.

- [ ] **Step 1: Confirm the T3 print function name**

Run: `grep -n "print\|agreement\|mallinfo" benchmarks/cpp-common/mallinfo_check.hpp`
Use the exact declared function (e.g. `print_t1_t3_agreement(FILE*)`) in Step 3. If it takes different arguments, adapt the call accordingly.

- [ ] **Step 2: Add the alloc-track/mallinfo link + verify data path constants**

In `cpp-graphchi/CMakeLists.txt`, link the executable against the cpp-common tracking libs:
```cmake
target_link_libraries(cpp_graphchi PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check)
```
(These target names come from `cpp-common/CMakeLists.txt`: `cpp_common_alloc_track`, `cpp_common_mallinfo_check`. Add `${CMAKE_SOURCE_DIR}/cpp-common` to the executable's include dirs if the headers are not already exported by those targets:)
```cmake
target_include_directories(cpp_graphchi PRIVATE ${CMAKE_SOURCE_DIR}/cpp-common)
```

- [ ] **Step 3: Replace `cpp-graphchi/main.cpp`**

The 6 stdout lines MUST be byte-exact (digest surface): `Found shards -- no need to preprocess`, `Set latent factor dimension to: 20`, `Initializing latent factors for <N> vertices`, `Creating 1 blocks`, `Total edges: <E>`, then after the run `Left <NL>, Right <NR>`.

```cpp
// cpp-graphchi — DaCapo graphchi ALS port (idiomatic C++). Orchestration.
#include "als_matrix_factorization.hpp"
#include "graph_chi_engine.hpp"
#include "huge_double_matrix.hpp"
#include "java_random.hpp"
#include "shard_loader.hpp"

#include "alloc_track.hpp"      // cpp-common T1
#include "mallinfo_check.hpp"   // cpp-common T3

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {

using namespace cpp_graphchi;

struct Options {
    std::string size = "small";
    int         threads = 1;      // single-threaded port; accepted, ignored beyond 1
    int         iters = 1;        // DaCapo invocation count
    int64_t     seed = 42;
    bool        alloc_stats = false;
    const char* dump_rmse = nullptr;
    const char* write_factors = nullptr;
    const char* dataset = nullptr;
    int         nshards = 0;      // 0 = auto
};

void usage(const char* argv0) {
    std::fprintf(stderr,
        "Usage: %s [-s small|default] [-t 1] [-n N] [--seed N] "
        "[--alloc-stats] [--dump-rmse FILE] [--write-factors PFX] "
        "[--dataset PATH] [--nshards N]\n", argv0);
}

int default_nshards(const std::string& size) { return size == "large" ? 4 : 2; }

std::string resolve_base(const Options& o) {
    if (o.dataset) return o.dataset;
    const std::string dir = "../dacapo-23.11-MR2-chopin/dat/graphchi/";
    if (o.size == "small")   return dir + "netflix_mm_10K";
    if (o.size == "default") return dir + "netflix_mm_1M";
    if (o.size == "large")   return dir + "netflix_mm";
    return dir + "netflix_mm_10K";
}

// MatrixMarket array output identical to c-graphchi write_factor_matrix.
int write_factor_matrix(const std::string& path, const HugeDoubleMatrix& f,
                        int32_t row0, int32_t nrows) {
    std::FILE* fp = std::fopen(path.c_str(), "w");
    if (!fp) return -1;
    const int32_t ncols = f.num_cols();
    std::fprintf(fp, "%%%%MatrixMarket matrix array real general\n");
    std::fprintf(fp, "%d %d\n", static_cast<int>(ncols), static_cast<int>(nrows));
    for (int32_t r = 0; r < nrows; r++) {
        const double* row = f.row(row0 + r);
        for (int32_t c = 0; c < ncols; c++) std::fprintf(fp, "%.10g\n", row[c]);
    }
    std::fclose(fp);
    return 0;
}

int parse_args(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", name); std::exit(2); }
            return argv[++i];
        };
        if (!std::strcmp(a, "-s")) o.size = next("-s");
        else if (!std::strcmp(a, "-t")) o.threads = std::atoi(next("-t"));
        else if (!std::strcmp(a, "-n")) o.iters = std::atoi(next("-n"));
        else if (!std::strcmp(a, "--seed")) o.seed = std::strtoll(next("--seed"), nullptr, 10);
        else if (!std::strcmp(a, "--alloc-stats")) o.alloc_stats = true;
        else if (!std::strcmp(a, "--dump-rmse")) o.dump_rmse = next("--dump-rmse");
        else if (!std::strcmp(a, "--write-factors")) o.write_factors = next("--write-factors");
        else if (!std::strcmp(a, "--dataset")) o.dataset = next("--dataset");
        else if (!std::strcmp(a, "--nshards")) o.nshards = std::atoi(next("--nshards"));
        else if (!std::strcmp(a, "-h") || !std::strcmp(a, "--help")) { usage(argv[0]); return 1; }
        else { std::fprintf(stderr, "unknown arg: %s\n", a); usage(argv[0]); return 2; }
    }
    return 0;
}

int run(const Options& o) {
    const std::string base = resolve_base(o);
    const int nshards = o.nshards > 0 ? o.nshards : default_nshards(o.size);

    LoadedGraph g = load_pre_sharded(base, nshards);

    // DaCapo-compatible pre-iteration stdout (digest surface).
    std::printf("Found shards -- no need to preprocess\n");
    std::printf("Set latent factor dimension to: %d\n", ALSMatrixFactorization::kD);
    std::printf("Initializing latent factors for %d vertices\n", g.num_vertices);
    std::printf("Creating 1 blocks\n");
    std::printf("Total edges: %lld\n", static_cast<long long>(g.total_edges));

    HugeDoubleMatrix factors(g.num_vertices, ALSMatrixFactorization::kD);
    JavaRandom rng(o.seed);
    factors.randomize(rng);

    ALSMatrixFactorization program(factors);
    EngineConfig cfg;  // num_iterations = 5
    GraphChiEngine engine(g.shards, cfg);

    if (o.alloc_stats) track_allocs = 1;

    if (o.dump_rmse) {
        std::FILE* rf = std::fopen(o.dump_rmse, "w");
        if (!rf) { std::perror(o.dump_rmse); return 1; }
        std::fprintf(rf, "iter\trmse\n");
        for (int it = 0; it < cfg.num_iterations; it++) {
            GraphChiContext ctx{it, cfg.num_iterations, /*measure=*/true};
            program.begin_iteration();
            engine.run_iteration(program, ctx);
            std::fprintf(rf, "%d\t%.10g\n", it, program.rmse());
        }
        std::fclose(rf);
    } else {
        for (int it = 0; it < cfg.num_iterations; it++) {
            GraphChiContext ctx{it, cfg.num_iterations, /*measure=*/false};
            ctx.measure = ctx.is_last_iteration();
            if (ctx.measure) program.begin_iteration();
            engine.run_iteration(program, ctx);
        }
    }

    if (o.alloc_stats) {
        track_allocs = 0;
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);  // adapt to actual signature from Step 1
    }

    if (o.write_factors) {
        const std::string pfx = o.write_factors;
        if (write_factor_matrix(pfx + "_U.mm", factors, 0, g.NL) ||
            write_factor_matrix(pfx + "_M.mm", factors, g.NL, g.NR)) {
            std::fprintf(stderr, "write factors failed\n"); return 1;
        }
    }

    std::printf("Left %d, Right %d\n", g.NL, g.NR);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    const int rc = parse_args(argc, argv, o);
    if (rc == 1) return 0;   // --help
    if (rc != 0) return rc;  // parse error
    try {
        int last = 0;
        for (int n = 0; n < o.iters; n++) last = run(o);  // DaCapo -n invocation loop
        return last;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "cpp-graphchi: %s\n", e.what());
        return 1;
    }
}
```

- [ ] **Step 4: Build; verify -h and (if data present) a real run**

Run (from `benchmarks/`):
```bash
cmake -S . -B build >/dev/null && cmake --build build -j --target cpp_graphchi
./build/cpp-graphchi/cpp_graphchi -h
# If DaCapo data present:
./build/cpp-graphchi/cpp_graphchi -s small
```
Expected: `-h` exits 0. With data, stdout is exactly:
```
Found shards -- no need to preprocess
Set latent factor dimension to: 20
Initializing latent factors for 9797 vertices
Creating 1 blocks
Total edges: 10000
Left 9789, Right 8
```

- [ ] **Step 5: Commit**

```bash
cd benchmarks && git add cpp-graphchi/main.cpp cpp-graphchi/CMakeLists.txt
git commit -m "feat(cpp-graphchi): main orchestration, DaCapo stdout, alloc/rmse/factor output"
```

---

## Task 10: Equivalence gates — digest, RMSE cross-check, determinism, sanity; own goldens

**Files:**
- Create: `cpp-graphchi/test_cpp_graphchi_equivalence.py`, `cpp-graphchi/golden/rmse_small.txt`, `cpp-graphchi/golden/rmse_default.txt`
- Modify: `cpp-graphchi/CMakeLists.txt`

**Interfaces:**
- Consumes: the `cpp_graphchi` binary at `build/cpp-graphchi/cpp_graphchi`, DaCapo data, and `../c-graphchi/golden/rmse_{small,default}.txt`.

- [ ] **Step 1: Generate cpp-graphchi's own RMSE goldens (requires DaCapo data)**

Run (from `benchmarks/cpp-graphchi/`, with a Release build present):
```bash
BIN=../build/cpp-graphchi/cpp_graphchi
$BIN -s small   --seed 42 -t 1 --dump-rmse golden/rmse_small.txt
$BIN -s default --seed 42 -t 1 --dump-rmse golden/rmse_default.txt
cat golden/rmse_small.txt
```
Expected: 5 iterations, RMSE monotonically decreasing. **Sanity-gate before committing:** compare against `../c-graphchi/golden/rmse_small.txt` — values should agree to ~1e-6 relative (Eigen LLT vs the C Cholesky). If they differ by more than ~1e-4, STOP and investigate accumulation order before trusting the port.

- [ ] **Step 2: Write `cpp-graphchi/test_cpp_graphchi_equivalence.py`**

```python
"""cpp-graphchi equivalence gates.

Mirrors perf_harness/tests/test_graphchi_equivalence.py but for the C++ port:
  1. DaCapo stdout digest (small + default).
  2. RMSE matches cpp-graphchi's own committed golden (determinism, tol 1e-9).
  3. RMSE cross-checks the independent C port's golden (tol 1e-6).
  4. Self-determinism of written factor matrices.
  5. RMSE sanity (monotone decreasing, final in [0.5, 2.0]).

Skips when the binary or DaCapo data is absent.
"""
import hashlib
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent          # benchmarks/cpp-graphchi
BENCH = HERE.parent                              # benchmarks/
CGC = BENCH / "c-graphchi"
DATA = BENCH / "dacapo-23.11-MR2-chopin" / "dat" / "graphchi" / "netflix_mm_10K.2.intervalsjava"


def _bin():
    for cand in (BENCH / "build" / "cpp-graphchi" / "cpp_graphchi",
                 BENCH / "build-release" / "cpp-graphchi" / "cpp_graphchi"):
        if cand.exists():
            return cand
    pytest.skip("cpp_graphchi not built")


def _need_data():
    if not DATA.exists():
        pytest.skip(f"DaCapo graphchi data absent ({DATA})")


def _dacapo_digest(text: str) -> str:
    h = hashlib.sha1()
    for ln in text.splitlines():
        h.update(ln.encode())
    return h.hexdigest()


def _parse_rmse(p: Path):
    out = []
    for ln in Path(p).read_text().splitlines():
        ln = ln.strip()
        if not ln or ln.startswith("iter"):
            continue
        a, b = ln.split("\t")
        out.append((int(a), float(b)))
    return out


@pytest.mark.parametrize("size,expected", [
    ("small",   "6a08dea2a5b755413590be90c078c46371a918ba"),
    ("default", "126f6aeacab78c149301e53aad35bd5bfead5686"),
])
def test_dacapo_stdout_digest(size, expected):
    b = _bin(); _need_data()
    out = subprocess.run([str(b), "-s", size], check=True,
                         capture_output=True, text=True, cwd=str(BENCH))
    got = _dacapo_digest(out.stdout)
    assert got == expected, f"size={size} got={got}\nstdout:\n{out.stdout}"


@pytest.mark.parametrize("size", ["small", "default"])
def test_rmse_matches_own_golden(size):
    b = _bin(); _need_data()
    tsv = HERE / "scratch" / f"rmse_own_{size}.tsv"
    tsv.parent.mkdir(exist_ok=True)
    subprocess.run([str(b), "-s", size, "--seed", "42", "-t", "1",
                    "--dump-rmse", str(tsv)], check=True, cwd=str(BENCH))
    got = _parse_rmse(tsv)
    gold = _parse_rmse(HERE / "golden" / f"rmse_{size}.txt")
    assert len(got) == len(gold) == 5
    for (gi, gv), (hi, hv) in zip(got, gold):
        assert gi == hi
        assert abs(gv - hv) / max(abs(hv), 1e-12) < 1e-9, f"{size} iter {gi}: {gv} vs {hv}"


@pytest.mark.parametrize("size", ["small", "default"])
def test_rmse_cross_checks_c_port(size):
    b = _bin(); _need_data()
    cgold = CGC / "golden" / f"rmse_{size}.txt"
    if not cgold.exists():
        pytest.skip(f"c-graphchi golden absent ({cgold})")
    got = _parse_rmse(HERE / "golden" / f"rmse_{size}.txt")
    gold = _parse_rmse(cgold)
    assert len(got) == len(gold) == 5
    for (gi, gv), (_, hv) in zip(got, gold):
        assert abs(gv - hv) / max(abs(hv), 1e-12) < 1e-6, \
            f"C++ vs C mismatch {size} iter {gi}: {gv} vs {hv}"


def test_self_determinism_small():
    b = _bin(); _need_data()
    scratch = HERE / "scratch"; scratch.mkdir(exist_ok=True)
    for tag in ("run1", "run2"):
        subprocess.run([str(b), "-s", "small", "--seed", "42", "-t", "1",
                        "--write-factors", str(scratch / f"eq_{tag}")],
                       check=True, cwd=str(BENCH))
    for kind in ("U", "M"):
        a = (scratch / f"eq_run1_{kind}.mm").read_bytes()
        c = (scratch / f"eq_run2_{kind}.mm").read_bytes()
        assert a == c, f"{kind} factor matrices differ across runs"


def test_rmse_sanity_small():
    b = _bin(); _need_data()
    tsv = HERE / "scratch" / "rmse_sanity_small.tsv"
    tsv.parent.mkdir(exist_ok=True)
    subprocess.run([str(b), "-s", "small", "--seed", "42", "-t", "1",
                    "--dump-rmse", str(tsv)], check=True, cwd=str(BENCH))
    vals = [v for _, v in _parse_rmse(tsv)]
    assert 0.5 <= vals[-1] <= 2.0, f"final RMSE {vals[-1]} out of [0.5,2.0]"
    for i in range(1, len(vals)):
        assert vals[i] <= vals[i-1] + 1e-9, f"RMSE increased at iter {i}: {vals}"
```

- [ ] **Step 3: Register the equivalence suite as a (slow) CTest**

Append to `cpp-graphchi/CMakeLists.txt`:
```cmake
add_test(
    NAME    cpp_graphchi_equivalence
    COMMAND pytest -x -q test_cpp_graphchi_equivalence.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_graphchi_equivalence PROPERTIES
    LABELS "slow;equivalence")
```

- [ ] **Step 4: Run the suite**

Run (from `benchmarks/cpp-graphchi/`, Release build present + DaCapo data):
```bash
python3 -m pytest test_cpp_graphchi_equivalence.py -v
```
Expected: all tests PASS (or SKIP if data absent). Digests match; C++ RMSE matches its own golden (1e-9) and the C port's golden (1e-6); determinism + sanity hold.

- [ ] **Step 5: Commit**

```bash
cd benchmarks && git add cpp-graphchi/test_cpp_graphchi_equivalence.py cpp-graphchi/golden/rmse_small.txt cpp-graphchi/golden/rmse_default.txt cpp-graphchi/CMakeLists.txt
git commit -m "test(cpp-graphchi): digest + RMSE cross-check + determinism gates, goldens"
```

---

## Task 11: FIDELITY.md, alloc-shape check, submodule pointer bump

**Files:**
- Create: `cpp-graphchi/FIDELITY.md`
- Modify: parent-repo submodule pointer

**Interfaces:** none (documentation + integration).

- [ ] **Step 1: Capture an allocation-shape sample (requires data)**

Run (from `benchmarks/`):
```bash
./build/cpp-graphchi/cpp_graphchi -s default --seed 42 -t 1 --alloc-stats 2>alloc_default.txt
grep -i "alloc\|bytes\|bucket" alloc_default.txt | head
```
Confirm per-update allocation count scales with the number of vertex updates (5 iters × updated vertices × 2 workspaces). Record the numbers for `FIDELITY.md`. Then remove the temp file: `rm alloc_default.txt`.

- [ ] **Step 2: Write `cpp-graphchi/FIDELITY.md`**

```markdown
# cpp-graphchi Fidelity Assessment

## Status: development (single-threaded)

Idiomatic C++ port mirroring edu.cmu.graphchi.* + Apache Commons Math. Ports
the Java class structure (GraphChiEngine / MemoryShard / ChiVertex /
HugeDoubleMatrix / RealMatrix/RealVector/CholeskyDecomposition over Eigen).
The C port (../c-graphchi) is an algorithm + binary-format reference only.

## Validation gates (all at seed=42, -t 1)

Run: `python3 -m pytest cpp-graphchi/test_cpp_graphchi_equivalence.py -v`

1. DaCapo stdout digest — small `6a08dea2…`, default `126f6aea…` (exact).
2. RMSE vs cpp-graphchi's own golden — tol 1e-9 (determinism).
3. RMSE cross-check vs the independent C port's golden — tol 1e-6.
   (Eigen LLT vs the C vendored Cholesky; independent-implementation agreement.)
4. Self-determinism — repeated runs write byte-identical factor matrices.
5. Sanity — RMSE strictly decreasing; final in [0.5, 2.0].
6. Unit tests: JavaRandom (100 nextDouble vs Java), linalg SPD solve,
   ChiVertex/HugeDoubleMatrix randomize order, MemoryShard src_range,
   loader counts on netflix_mm_10K, 5-iter ALS on a synthetic graph.

## Reproduction

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
ctest --test-dir build -R cpp_graphchi --output-on-failure       # unit + integration
python3 -m pytest cpp-graphchi/test_cpp_graphchi_equivalence.py   # equivalence (needs data)
```

## Allocation shape

Per vertex update allocates a heap RealMatrix(20,20) + RealVector(20) (Eigen
dynamic) + a Cholesky — mirroring Java's per-update new BlockRealMatrix /
new ArrayRealVector. Verified via `--alloc-stats` (T1) that per-update
allocations scale with vertex-update count. <insert captured numbers>.

## Caveats

- **Single-threaded.** Java's GraphChi runs vertex updates across a parallel
  executor (setEnableDeterministicExecution(false)); this port is sequential.
  It therefore understates concurrent allocator pressure and is NOT a clean
  isolation of GC cost. Multithreading (a ThreadPool mirroring ExecutorService)
  is deferred.
- `large` size and on-the-fly sharding are out of scope.
- RMSE has no deterministic Java oracle (Java is non-deterministic); goldens
  are the port's own seed=42 run, cross-checked against the C port.
```

- [ ] **Step 3: Full clean build + test gate**

Run (from `benchmarks/`):
```bash
cmake --build build -j
ctest --test-dir build -R cpp_graphchi --output-on-failure
```
Expected: all `cpp_graphchi_*` unit tests PASS; integration/equivalence PASS or SKIP depending on data. No build warnings from cpp-graphchi sources.

- [ ] **Step 4: Commit inside submodule, then bump the parent pointer**

```bash
cd benchmarks
git add cpp-graphchi/FIDELITY.md
git commit -m "docs(cpp-graphchi): FIDELITY.md — gates, alloc shape, single-thread caveat"
cd ..
git add benchmarks
git commit -m "chore: bump benchmarks submodule — cpp-graphchi port (single-threaded)"
```

---

## Self-Review

**Spec coverage:**
- Class mirroring (§4 spec) → Tasks 4,5,7,8 (ChiVertex, MemoryShard/VertexInterval, ALSMatrixFactorization, GraphChiEngine, linalg wrappers Task 3, JavaRandom Task 2, HugeDoubleMatrix Task 4). ✔
- Ownership/allocation churn (§3 spec) → Task 7 per-update Eigen dynamic workspaces + Task 8 per-sub-interval window; §Task 11 alloc-shape check. ✔
- Eigen dynamic-only requirement → Task 3 (comments + types), Global Constraints. ✔
- C++ loader (§6 spec) → Task 6. ✔
- Single-threaded (§5 spec) → Task 8 (no pool), Global Constraints, FIDELITY caveat. ✔
- Validation gates (§9 spec) → Task 10 (digest, RMSE own+cross, determinism, sanity), unit tests Tasks 2–6,8. ✔
- CLI convention (§8 spec) → Task 9. ✔
- Deliverables/layout (§10 spec) → File Structure + all tasks. ✔

**Placeholder scan:** No TBD/TODO. One deliberate `<insert captured numbers>` in FIDELITY.md is filled from Task 11 Step 1 output. The T3 print call in Task 9 is gated on Step 1 verifying the exact function name in `cpp-common/mallinfo_check.hpp`.

**Type consistency:** `load_pre_sharded`/`LoadedGraph` (Task 6) consumed by Task 9; `MemoryShard` public arrays + `src_range`/`build_src_offsets` (Task 5) consumed by Tasks 6,8; `ALSMatrixFactorization`/`GraphChiContext`/`EngineConfig`/`GraphChiEngine` signatures consistent across Tasks 7,8,9; `HugeDoubleMatrix::row/randomize/num_cols/num_rows` consistent Tasks 4,7,8,9; `ChiVertex::edge/num_edges/add_edge/reserve` consistent Tasks 4,7,8. Digest strings identical between Task 9 and the c-graphchi reference. ✔
