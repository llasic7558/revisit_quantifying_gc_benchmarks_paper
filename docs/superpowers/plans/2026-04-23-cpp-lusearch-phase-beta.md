# cpp-lusearch Phase β — IndexReader Hierarchy + BM25 Scoring Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add the `Similarity`/`BM25Similarity` scoring layer and the `IndexReader` hierarchy that wraps Phase α's `SimplifiedInvIndex` into Lucene-shaped reader classes. Together this is everything below `IndexSearcher` — the scoring layer Phase γ will glue into a query pipeline.

**Architecture:** Three subsystems in one plan. (1) Lucene's SmallFloat byte⇄int4 norm encoding + BM25 formulas, transliterated byte-identical from `c-lusearch/norms.c` and `c-lusearch/searcher.c` (both already proven byte-identical vs Java Lucene). (2) Stats data classes (`CollectionStatistics`, `TermStatistics`) mirroring Lucene's API. (3) `Similarity` / `BM25Similarity` scoring machinery + `IndexReader` / `LeafReader` / `SegmentReader` hierarchy wrapping Phase α's `SimplifiedInvIndex`. The `main.cpp` smoke test extends to compute BM25 scores for a real term's postings, printing them — sanity check that scoring wires up end-to-end.

**Tech Stack:** C++17, CMake 3.16+. Phase α foundation (`BytesRef`, `Term`, `PriorityQueue`, `SimplifiedInvIndex`, `Terms`, `PostingsEnum`). No new dependencies.

**Reference files:**
- `docs/superpowers/specs/2026-04-23-cpp-lusearch-design.md` — §7 fidelity rules
- `cpp-lusearch/REACHABLE_SET.md` — empirical scope
- `cpp-lusearch/PORT_POLICY.md` — hot-full / cold-stub policy
- `docs/superpowers/plans/2026-04-23-cpp-lusearch-phase-alpha.md` — Phase α foundation (done)
- `c-lusearch/norms.c` — SmallFloat encoding reference (byte-identical vs Java)
- `c-lusearch/searcher.c` — BM25 formula reference (byte-identical vs Java)
- `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/SmallFloat.java` — Java source for method signatures
- `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/search/similarities/BM25Similarity.java` — Java source for class structure
- `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/IndexReader.java`, `LeafReader.java`, `SegmentReader.java` — IndexReader hierarchy

---

## File structure after this plan

**Created in `cpp-common/lucene/`:**
- `SmallFloat.{hpp,cpp}` + `test_small_float_main.cpp`
- `CollectionStatistics.hpp` + `TermStatistics.hpp` (header-only; POD-ish structs with constructors)
- `Similarity.{hpp,cpp}` + `SimScorer.{hpp,cpp}` — abstract bases, no tests of their own (they're abstract)
- `BM25Similarity.{hpp,cpp}` + `test_bm25_similarity_main.cpp`

**Created in `cpp-lusearch/`:**
- `IndexReader.{hpp,cpp}` (abstract)
- `LeafReader.{hpp,cpp}` (abstract)
- `SegmentReader.{hpp,cpp}` (concrete) + `test_segment_reader_main.cpp`

**Modified:**
- `cpp-common/lucene/CMakeLists.txt` — append library + test targets
- `cpp-lusearch/CMakeLists.txt` — append library + test targets, add new libs to `cpp_lusearch` link line
- `cpp-lusearch/main.cpp` — extend Phase α smoke test to compute BM25 scores

---

## Task 1: `SmallFloat` — byte-identical norm encoding

**Files:**
- Create: `cpp-common/lucene/SmallFloat.hpp`
- Create: `cpp-common/lucene/SmallFloat.cpp`
- Create: `cpp-common/lucene/test_small_float_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/SmallFloat.java`

**Algorithm reference:** `c-lusearch/norms.c` — this C file is byte-identical vs Java SmallFloat. Transliterate it into C++ / `namespace lucene::SmallFloat` free functions.

`BM25Similarity` uses `SmallFloat.intToByte4()` to encode doc lengths into 1-byte norms, and precomputes a 256-entry `LENGTH_TABLE` of decoded norm values for fast scoring. This implementation must produce the exact same bytes and the exact same decoded ints as Java — otherwise Phase δ's equivalence test will fail with score mismatches even though the algorithm "looks right."

**Public interface:**

```cpp
namespace lucene {
namespace SmallFloat {
    // Encode a doc length as a 1-byte norm. Values < 24 stored directly;
    // larger values quantized via int4 encoding (4 significant bits).
    // Saturates at 255.
    uint8_t intToByte4(int32_t i);

    // Inverse: decode a norm byte back to an int length (with quantization).
    int32_t byte4ToInt(uint8_t b);
}
}
```

- [ ] **Step 1: Write failing test with known vectors**

Create `cpp-common/lucene/test_small_float_main.cpp`:

```cpp
#include "SmallFloat.hpp"
#include <climits>
#include <cstdint>
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)
#define CHECK_EQ(a, b) do { if ((a) != (b)) { \
    std::fprintf(stderr, "FAIL line %d: %s != %s (%ld vs %ld)\n", __LINE__, #a, #b, \
                 static_cast<long>(a), static_cast<long>(b)); failures++; }} while (0)

int main() {
    using namespace lucene::SmallFloat;

    // Subnormal range: 0..23 stored directly.
    for (int i = 0; i < 24; i++) {
        CHECK_EQ(intToByte4(i), static_cast<uint8_t>(i));
        CHECK_EQ(byte4ToInt(static_cast<uint8_t>(i)), i);
    }

    // First non-subnormal: byte=24 ↔ int=24.
    CHECK_EQ(intToByte4(24), 24);
    CHECK_EQ(byte4ToInt(24), 24);

    // Int4 subnormal portion (encoded 24..31 map to values 24..31 one-to-one).
    for (int i = 24; i < 32; i++) {
        CHECK_EQ(intToByte4(i), static_cast<uint8_t>(i));
        CHECK_EQ(byte4ToInt(static_cast<uint8_t>(i)), i);
    }

    // Int4 normal portion: byte=32 ↔ value=32 (first normal-range entry).
    //   encoded=8 (byte=32): shift_field=1, mantissa=0, shift=0, value=(0|8)<<0 = 8 -> +24 = 32
    CHECK_EQ(byte4ToInt(32), 32);

    // Quantization kicks in where adjacent bytes map to non-adjacent decoded values.
    //   byte=40 -> int4 encoded=16: shift_field=2, mantissa=0, shift=1, value=(0|8)<<1=16 -> +24=40
    //   byte=41 -> int4 encoded=17: shift_field=2, mantissa=1, shift=1, value=(1|8)<<1=18 -> +24=42
    //   byte=42 -> int4 encoded=18: shift_field=2, mantissa=2, shift=1, value=(2|8)<<1=20 -> +24=44
    CHECK_EQ(byte4ToInt(40), 40);
    CHECK_EQ(byte4ToInt(41), 42);  // skips 41 due to quantization
    CHECK_EQ(byte4ToInt(42), 44);

    // Round-trip with quantization: encoding 41 should give the byte that
    // decodes back to the quantized value closest to (but not exceeding) 41 — which is 40.
    CHECK_EQ(intToByte4(41), 40);  // 41 quantizes down to 40 (byte=40 decodes to 40)
    CHECK_EQ(intToByte4(42), 41);  // 42 maps to byte=41 (which decodes to 42)
    CHECK_EQ(intToByte4(43), 41);  // 43 quantizes down to 42 (byte=41 decodes to 42)
    CHECK_EQ(intToByte4(44), 42);  // 44 maps to byte=42 (decodes to 44)

    // Larger values: quantization gets coarser as magnitude grows.
    // These test the upper range — exact values derivable from the algorithm.
    uint8_t enc_1000 = intToByte4(1000);
    int32_t dec_1000 = byte4ToInt(enc_1000);
    CHECK(dec_1000 >= 900 && dec_1000 <= 1000);  // within ~12.5% (4-bit mantissa)
    // Round-trip stability: encoding the decoded value gives back the same byte.
    CHECK_EQ(intToByte4(dec_1000), enc_1000);

    // Saturation: very large values cap at 255.
    CHECK_EQ(intToByte4(INT_MAX), 255);

    // Saturation round-trip stability: the decoded value of 255 must
    // re-encode to 255 (otherwise the saturation path has a bug).
    CHECK_EQ(intToByte4(byte4ToInt(255)), 255);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write declarations**

Create `cpp-common/lucene/SmallFloat.hpp`:

```cpp
#ifndef CPP_COMMON_LUCENE_SMALL_FLOAT_HPP
#define CPP_COMMON_LUCENE_SMALL_FLOAT_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/SmallFloat.java
// Byte-identical vs benchmarks/c-lusearch/norms.c (proven against Java).
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <cstdint>

namespace lucene {
namespace SmallFloat {

uint8_t intToByte4(int32_t i);
int32_t byte4ToInt(uint8_t b);

}  // namespace SmallFloat
}  // namespace lucene

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-common/lucene/SmallFloat.cpp`:

```cpp
#include "SmallFloat.hpp"

namespace lucene {
namespace SmallFloat {

namespace {

constexpr int NUM_FREE_VALUES = 24;

// Encode a 63-bit-range non-negative integer into 8 bits.
// Subnormals: values < 8 stored as-is.
// Normals: ((shift+1) << 3) | mantissa, where mantissa = 3 explicit bits
// after the leading 1-bit, and shift is how far that leading 1 is.
int long_to_int4(int64_t value) {
    if (value < 8) return static_cast<int>(value);
    // Highest set bit position (0-indexed).
    int bits = 0;
    {
        uint64_t v = static_cast<uint64_t>(value);
        while ((v >> (bits + 1)) != 0) bits++;
    }
    int shift = bits - 3;
    int mantissa = static_cast<int>((value >> shift) & 0x7);
    return ((shift + 1) << 3) | mantissa;
}

// Inverse of long_to_int4.
int64_t int4_to_long(int encoded) {
    if (encoded < 8) return static_cast<int64_t>(encoded);
    int shift_field = encoded >> 3;
    int mantissa = encoded & 7;
    int shift = shift_field - 1;
    return static_cast<int64_t>(mantissa | 8) << shift;
}

}  // namespace

uint8_t intToByte4(int32_t i) {
    if (i < NUM_FREE_VALUES) return static_cast<uint8_t>(i);
    int encoded = NUM_FREE_VALUES +
                  long_to_int4(static_cast<int64_t>(i - NUM_FREE_VALUES));
    return static_cast<uint8_t>(encoded < 255 ? encoded : 255);
}

int32_t byte4ToInt(uint8_t b) {
    int encoded = static_cast<int>(b);
    if (encoded < NUM_FREE_VALUES) return encoded;
    return static_cast<int32_t>(int4_to_long(encoded - NUM_FREE_VALUES)) + NUM_FREE_VALUES;
}

}  // namespace SmallFloat
}  // namespace lucene
```

Note: c-lusearch uses `__builtin_clzll` to find the highest set bit. The portable C++ above uses a while loop. Performance is not in the hot path (SmallFloat is called once per encoded norm during table precompute). If profiling later shows a hotspot, swap to `std::bit_width` (C++20) or `__builtin_clzll` (GCC/Clang; both our targets support it).

- [ ] **Step 4: Add targets to `cpp-common/lucene/CMakeLists.txt`**

Append:

```cmake
# SmallFloat — byte-identical Java SmallFloat encoding for BM25 norms.
add_library(cpp_common_lucene_small_float STATIC SmallFloat.cpp)
target_include_directories(cpp_common_lucene_small_float PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_small_float PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_small_float test_small_float_main.cpp)
target_link_libraries(cpp_common_lucene_test_small_float PRIVATE cpp_common_lucene_small_float)
target_compile_options(cpp_common_lucene_test_small_float PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_small_float COMMAND cpp_common_lucene_test_small_float)
set_tests_properties(cpp_common_lucene_small_float PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and run**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_small_float 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_small_float --output-on-failure
```

Expected: test passes, prints `OK`. If any `CHECK_EQ` fails, the SmallFloat implementation diverges from c-lusearch/Java — **stop and debug before proceeding**. This is the single most likely source of silent BM25 score mismatches in Phase δ.

- [ ] **Step 6: Commit**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
git add cpp-common/lucene/SmallFloat.hpp cpp-common/lucene/SmallFloat.cpp \
        cpp-common/lucene/test_small_float_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: SmallFloat norm encoding (byte-identical vs Java)"
```

---

## Task 2: `CollectionStatistics` + `TermStatistics` (header-only data classes)

**Files:**
- Create: `cpp-common/lucene/CollectionStatistics.hpp`
- Create: `cpp-common/lucene/TermStatistics.hpp`
- Create: `cpp-common/lucene/test_statistics_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:**
- `org.apache.lucene.search.CollectionStatistics` — field-level stats (maxDoc, docCount, sumTotalTermFreq, sumDocFreq)
- `org.apache.lucene.search.TermStatistics` — per-term stats (term BytesRef, docFreq, totalTermFreq)

Plain constructors + public fields. Java has getters; idiomatic C++ exposes fields directly. No behavior, no tests beyond "construction and field access works."

- [ ] **Step 1: Write `CollectionStatistics.hpp`**

```cpp
#ifndef CPP_COMMON_LUCENE_COLLECTION_STATISTICS_HPP
#define CPP_COMMON_LUCENE_COLLECTION_STATISTICS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.CollectionStatistics.
// Plain data class — field-level stats for a single indexed field.

#include <cstdint>
#include <string>

namespace lucene {

class CollectionStatistics {
public:
    std::string field;
    int64_t maxDoc;
    int64_t docCount;
    int64_t sumTotalTermFreq;
    int64_t sumDocFreq;

    CollectionStatistics(std::string f, int64_t md, int64_t dc,
                          int64_t sttf, int64_t sdf)
        : field(std::move(f)), maxDoc(md), docCount(dc),
          sumTotalTermFreq(sttf), sumDocFreq(sdf) {}
};

}  // namespace lucene

#endif
```

- [ ] **Step 2: Write `TermStatistics.hpp`**

```cpp
#ifndef CPP_COMMON_LUCENE_TERM_STATISTICS_HPP
#define CPP_COMMON_LUCENE_TERM_STATISTICS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TermStatistics.
// Plain data class — per-term stats used by Similarity scoring.

#include "BytesRef.hpp"
#include <cstdint>
#include <memory>

namespace lucene {

class TermStatistics {
public:
    std::shared_ptr<BytesRef> term;
    int64_t docFreq;
    int64_t totalTermFreq;

    TermStatistics(std::shared_ptr<BytesRef> t, int64_t df, int64_t ttf)
        : term(std::move(t)), docFreq(df), totalTermFreq(ttf) {}
};

}  // namespace lucene

#endif
```

- [ ] **Step 3: Write a minimal test**

Create `cpp-common/lucene/test_statistics_main.cpp`:

```cpp
#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    lucene::CollectionStatistics cs("body", 1000, 950, 500000, 250000);
    CHECK(cs.field == "body");
    CHECK(cs.maxDoc == 1000);
    CHECK(cs.docCount == 950);
    CHECK(cs.sumTotalTermFreq == 500000);
    CHECK(cs.sumDocFreq == 250000);

    auto term = std::make_shared<lucene::BytesRef>("lucene");
    lucene::TermStatistics ts(term, 42, 100);
    CHECK(ts.term.get() == term.get());
    CHECK(ts.docFreq == 42);
    CHECK(ts.totalTermFreq == 100);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 4: Add test target to CMakeLists**

Headers are header-only; no library. Just a test target:

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
# CollectionStatistics + TermStatistics are header-only data classes.
# Single test target exercises both.
add_executable(cpp_common_lucene_test_statistics test_statistics_main.cpp)
target_include_directories(cpp_common_lucene_test_statistics PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_common_lucene_test_statistics PRIVATE cpp_common_lucene_bytesref)
target_compile_options(cpp_common_lucene_test_statistics PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_statistics COMMAND cpp_common_lucene_test_statistics)
set_tests_properties(cpp_common_lucene_statistics PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and run**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_statistics 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_statistics --output-on-failure
```

Expected: test passes, `OK`.

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/CollectionStatistics.hpp cpp-common/lucene/TermStatistics.hpp \
        cpp-common/lucene/test_statistics_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: CollectionStatistics + TermStatistics data classes"
```

---

## Task 3: `Similarity` + `SimScorer` abstract

**Files:**
- Create: `cpp-common/lucene/Similarity.hpp`
- Create: `cpp-common/lucene/Similarity.cpp`
- Create: `cpp-common/lucene/SimScorer.hpp`
- Create: `cpp-common/lucene/SimScorer.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:**
- `org.apache.lucene.search.similarities.Similarity` — abstract scoring strategy
- `Similarity.SimScorer` — nested abstract scorer; port as top-level class

Minimal surface for Phase β:
- `Similarity::scorer(boost, CollectionStatistics, TermStatistics...)` → `shared_ptr<SimScorer>`
- `SimScorer::score(float freq, int64_t norm)` → float

Lucene's `SimScorer::score` takes the current term frequency and the doc's encoded norm byte (passed as `int64_t` in Java because norms are stored as longs; we keep the same type for faithfulness).

Java's SimScorer also has `explain()` — cold in our profile (never called during BM25 scoring in DaCapo lusearch). Stub per PORT_POLICY.md Rule 3 (throw if hit).

- [ ] **Step 1: Write `SimScorer.hpp`**

```cpp
#ifndef CPP_COMMON_LUCENE_SIM_SCORER_HPP
#define CPP_COMMON_LUCENE_SIM_SCORER_HPP

// Mirrors Apache Lucene 9.7.0 Similarity.SimScorer (nested in Similarity.java).
// Abstract scorer — concrete subclasses (e.g. BM25Scorer) supply the formula.

#include <cstdint>

namespace lucene {

class SimScorer {
public:
    virtual ~SimScorer() = default;

    // Score a single (freq, norm) pair for the current doc.
    // freq is the term frequency in this doc; norm is the encoded norm byte
    // (passed as int64_t to match Java's signature; only the low 8 bits matter).
    virtual float score(float freq, int64_t norm) = 0;
};

}  // namespace lucene

#endif
```

- [ ] **Step 2: Write `SimScorer.cpp`** (empty — just for build hygiene)

```cpp
#include "SimScorer.hpp"

// Nothing to define — SimScorer is pure abstract. File exists so CMake can
// create a library target that concrete subclasses link against.

namespace lucene {
// Intentionally empty.
}
```

- [ ] **Step 3: Write `Similarity.hpp`**

```cpp
#ifndef CPP_COMMON_LUCENE_SIMILARITY_HPP
#define CPP_COMMON_LUCENE_SIMILARITY_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.similarities.Similarity.
// Abstract scoring strategy; BM25Similarity is the concrete we port.

#include "CollectionStatistics.hpp"
#include "SimScorer.hpp"
#include "TermStatistics.hpp"
#include <memory>
#include <vector>

namespace lucene {

class Similarity {
public:
    virtual ~Similarity() = default;

    // Build a scorer for the given (collection, term-set) stats.
    // Lucene's signature allows multi-term scorers (phrase queries etc.);
    // for Phase β we only need single-term. The vector makes future phrase
    // support straightforward without breaking the interface.
    virtual std::shared_ptr<SimScorer> scorer(
        float boost,
        const CollectionStatistics& collectionStats,
        const std::vector<TermStatistics>& termStats) = 0;
};

}  // namespace lucene

#endif
```

- [ ] **Step 4: Write `Similarity.cpp`** (empty sibling of SimScorer.cpp)

```cpp
#include "Similarity.hpp"

// Nothing to define — Similarity is pure abstract.

namespace lucene {
// Intentionally empty.
}
```

- [ ] **Step 5: Add library targets to CMakeLists.txt**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
# Similarity + SimScorer abstract scoring bases.
# BM25Similarity (Task 4) is the concrete implementation.
add_library(cpp_common_lucene_sim_scorer STATIC SimScorer.cpp)
target_include_directories(cpp_common_lucene_sim_scorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_sim_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_library(cpp_common_lucene_similarity STATIC Similarity.cpp)
target_include_directories(cpp_common_lucene_similarity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_similarity PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_similarity PUBLIC
    cpp_common_lucene_sim_scorer cpp_common_lucene_bytesref)
```

No unit tests — the classes are pure abstract and have no behavior of their own. Task 4 (BM25Similarity) is the first test that exercises the interface.

- [ ] **Step 6: Build**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_similarity 2>&1 | tail -5
```

Expected: `Built target cpp_common_lucene_similarity` clean.

- [ ] **Step 7: Commit**

```bash
git add cpp-common/lucene/SimScorer.hpp cpp-common/lucene/SimScorer.cpp \
        cpp-common/lucene/Similarity.hpp cpp-common/lucene/Similarity.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: Similarity + SimScorer abstract scoring bases"
```

---

## Task 4: `BM25Similarity` concrete

**Files:**
- Create: `cpp-common/lucene/BM25Similarity.hpp`
- Create: `cpp-common/lucene/BM25Similarity.cpp`
- Create: `cpp-common/lucene/test_bm25_similarity_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/search/similarities/BM25Similarity.java`
**Algorithm reference:** `c-lusearch/searcher.c` — proven byte-identical vs Java.

BM25 has two parts:
1. **`BM25Similarity::scorer(boost, colStats, termStats)`** — builds a `BM25Scorer` with precomputed per-norm inverse cache.
2. **`BM25Scorer::score(freq, norm)`** — computes the score for a single (freq, norm) pair using the precomputed cache.

**Lucene's formula (matches c-lusearch/searcher.c):**

```
// idf per term:
idf = log(1 + (docCount - docFreq + 0.5) / (docFreq + 0.5))

// weight = boost * idf (Lucene multiplies idf across all terms; single-term = just idf*boost)
weight = boost * idf

// cache[norm_byte] precomputed:
cache[i] = 1.0 / (k1 * ((1 - b) + b * LENGTH_TABLE[i] / avgDocLength))
where LENGTH_TABLE[i] = (float)SmallFloat.byte4ToInt(i)
      avgDocLength = (float)(sumTotalTermFreq / docCount)

// score per (freq, norm):
normInverse = cache[norm & 0xFF]
score = weight - weight / (1 + freq * normInverse)
```

BM25 defaults: `k1 = 1.2f`, `b = 0.75f`.

**Public interface:**

```cpp
namespace lucene {

class BM25Scorer : public SimScorer {
public:
    BM25Scorer(float weight, float* norm_cache_256);  // cache owned externally (BM25Similarity holds it)

    float score(float freq, int64_t norm) override;

private:
    float weight_;
    float* cache_;  // [256] inverse-norm cache, not owned
};

class BM25Similarity : public Similarity {
public:
    BM25Similarity();  // default k1=1.2, b=0.75
    BM25Similarity(float k1, float b);

    std::shared_ptr<SimScorer> scorer(
        float boost,
        const CollectionStatistics& collectionStats,
        const std::vector<TermStatistics>& termStats) override;

private:
    float k1_;
    float b_;

    // Per-scorer cache is held in the SimScorer subclass so the Similarity
    // can be stateless and thread-safe across queries.
};

}  // namespace lucene
```

Actually the cache needs to live *somewhere*. The cleanest pattern: `BM25Scorer` owns its cache (a `std::array<float, 256>`), so `BM25Similarity::scorer` constructs a scorer with its cache built.

Revised interface:

```cpp
class BM25Scorer : public SimScorer {
public:
    BM25Scorer(float weight, const std::array<float, 256>& cache);
    float score(float freq, int64_t norm) override;

private:
    float weight_;
    std::array<float, 256> cache_;  // owned; copied in ctor
};
```

- [ ] **Step 1: Write failing test using real c-luindex data**

Create `cpp-common/lucene/test_bm25_similarity_main.cpp`:

```cpp
#include "BM25Similarity.hpp"
#include "BytesRef.hpp"
#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Plausible stats for a Wikipedia-shaped corpus (matching c-luindex small).
    lucene::CollectionStatistics cs("body",
                                    /*maxDoc*/ 6000,
                                    /*docCount*/ 6000,
                                    /*sumTotalTermFreq*/ 13392584,
                                    /*sumDocFreq*/ 0);

    auto term = std::make_shared<lucene::BytesRef>("anarchism");
    // docFreq 41 (from Phase α smoke test: 'anarchism' had 41 postings in c-luindex small)
    std::vector<lucene::TermStatistics> termStats;
    termStats.emplace_back(term, /*docFreq*/ 41, /*totalTermFreq*/ 200);

    lucene::BM25Similarity sim;  // defaults k1=1.2, b=0.75
    auto scorer = sim.scorer(/*boost*/ 1.0f, cs, termStats);
    CHECK(scorer != nullptr);

    // Score a doc with freq=3, norm=127 (mid-range encoded length).
    float s = scorer->score(3.0f, 127);
    std::fprintf(stderr, "Score(freq=3, norm=127) = %.4f\n", s);
    // Plausibility: BM25 scores typically [0, 20] for real queries; this one
    // has idf ≈ log(1 + (6000-41+0.5)/(41+0.5)) ≈ log(146.7) ≈ 4.99. With freq=3
    // and a reasonable norm, the score should be in [0, 5].
    CHECK(s > 0.0f);
    CHECK(s < 10.0f);

    // freq=0 gives score=0 (weight - weight/(1 + 0) = 0).
    float s_zero = scorer->score(0.0f, 127);
    CHECK(std::fabs(s_zero) < 1e-6f);

    // Higher freq -> higher score (monotonic in freq).
    float s_low  = scorer->score(1.0f, 127);
    float s_high = scorer->score(10.0f, 127);
    CHECK(s_low < s_high);

    // All bytes work without crash.
    for (int b = 0; b < 256; b++) {
        float t = scorer->score(1.0f, static_cast<int64_t>(b));
        CHECK(t >= 0.0f);
        (void)t;
    }

    // Custom k1/b.
    lucene::BM25Similarity sim2(2.0f, 0.5f);
    auto scorer2 = sim2.scorer(1.0f, cs, termStats);
    float s2 = scorer2->score(3.0f, 127);
    // Different params → different score.
    CHECK(std::fabs(s2 - s) > 1e-4f);
    std::fprintf(stderr, "Score with k1=2.0, b=0.5: %.4f (default: %.4f)\n", s2, s);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write declarations**

Create `cpp-common/lucene/BM25Similarity.hpp`:

```cpp
#ifndef CPP_COMMON_LUCENE_BM25_SIMILARITY_HPP
#define CPP_COMMON_LUCENE_BM25_SIMILARITY_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/search/similarities/BM25Similarity.java
// BM25 formula matches benchmarks/c-lusearch/searcher.c (proven byte-identical vs Java).
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "Similarity.hpp"
#include <array>
#include <cstdint>

namespace lucene {

class BM25Scorer : public SimScorer {
public:
    BM25Scorer(float weight, const std::array<float, 256>& cache);
    float score(float freq, int64_t norm) override;

private:
    float weight_;
    std::array<float, 256> cache_;  // per-norm inverse cache
};

class BM25Similarity : public Similarity {
public:
    BM25Similarity();
    BM25Similarity(float k1, float b);

    std::shared_ptr<SimScorer> scorer(
        float boost,
        const CollectionStatistics& collectionStats,
        const std::vector<TermStatistics>& termStats) override;

    float k1() const { return k1_; }
    float b() const { return b_; }

private:
    float k1_;
    float b_;
};

}  // namespace lucene

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-common/lucene/BM25Similarity.cpp`:

```cpp
#include "BM25Similarity.hpp"
#include "SmallFloat.hpp"
#include <cmath>
#include <memory>

namespace lucene {

// ── BM25Scorer ────────────────────────────────────────────────────────────

BM25Scorer::BM25Scorer(float weight, const std::array<float, 256>& cache)
    : weight_(weight), cache_(cache) {}

float BM25Scorer::score(float freq, int64_t norm) {
    // Lucene's rewritten BM25: weight - weight / (1 + freq * normInverse).
    // cache_[i] holds the normInverse precomputed for norm byte i.
    float normInverse = cache_[static_cast<std::size_t>(norm & 0xFFLL)];
    return weight_ - weight_ / (1.0f + freq * normInverse);
}

// ── BM25Similarity ────────────────────────────────────────────────────────

BM25Similarity::BM25Similarity() : k1_(1.2f), b_(0.75f) {}
BM25Similarity::BM25Similarity(float k1, float b) : k1_(k1), b_(b) {}

std::shared_ptr<SimScorer> BM25Similarity::scorer(
    float boost,
    const CollectionStatistics& cs,
    const std::vector<TermStatistics>& termStats)
{
    // avgDocLength = (float)((double)sumTotalTermFreq / docCount), matching
    // c-lusearch/index_reader.c's computation. docCount of 0 is undefined per
    // Lucene; guard to avoid division-by-zero in malformed test inputs.
    float avgDocLength = cs.docCount > 0
        ? static_cast<float>(static_cast<double>(cs.sumTotalTermFreq) /
                             static_cast<double>(cs.docCount))
        : 0.0f;

    // IDF: for single-term (Phase β), just the one term's contribution.
    // Lucene's idfExplain for multi-term sums contributions across termStats;
    // we mirror that so phrase queries (Phase γ) get correct scoring.
    float idf = 0.0f;
    for (const auto& ts : termStats) {
        double numerator = static_cast<double>(cs.docCount) -
                           static_cast<double>(ts.docFreq) + 0.5;
        double denominator = static_cast<double>(ts.docFreq) + 0.5;
        idf += std::log(1.0 + numerator / denominator);
    }

    float weight = boost * idf;

    // Precompute per-norm inverse cache.
    // cache[i] = 1 / (k1 * ((1 - b) + b * dl / avgDocLength))
    //   where dl = (float)SmallFloat.byte4ToInt(i)
    std::array<float, 256> cache;
    if (avgDocLength <= 0.0f) {
        // Degenerate; fill cache with 1/k1 so scoring doesn't NaN.
        for (std::size_t i = 0; i < 256; i++) cache[i] = 1.0f / k1_;
    } else {
        for (std::size_t i = 0; i < 256; i++) {
            float dl = static_cast<float>(
                SmallFloat::byte4ToInt(static_cast<uint8_t>(i)));
            cache[i] = 1.0f / (k1_ * ((1.0f - b_) + b_ * dl / avgDocLength));
        }
    }

    return std::make_shared<BM25Scorer>(weight, cache);
}

}  // namespace lucene
```

- [ ] **Step 4: Add targets to CMakeLists**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
# BM25Similarity — concrete Similarity implementing Lucene's BM25.
add_library(cpp_common_lucene_bm25 STATIC BM25Similarity.cpp)
target_include_directories(cpp_common_lucene_bm25 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bm25 PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_bm25 PUBLIC
    cpp_common_lucene_similarity cpp_common_lucene_small_float)

add_executable(cpp_common_lucene_test_bm25 test_bm25_similarity_main.cpp)
target_link_libraries(cpp_common_lucene_test_bm25 PRIVATE cpp_common_lucene_bm25)
target_compile_options(cpp_common_lucene_test_bm25 PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_bm25 COMMAND cpp_common_lucene_test_bm25)
set_tests_properties(cpp_common_lucene_bm25 PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and run**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_bm25 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_bm25 --output-on-failure
```

Expected: test passes. stderr prints `Score(freq=3, norm=127) = <N>` and `Score with k1=2.0, b=0.5: <M> (default: <N>)`. N should be in [0, 5] for the 'anarchism' test case.

If scores are NaN, negative, or wildly out of range, debug before continuing. Common bugs:
- `avgDocLength` computed as integer instead of float (loses precision)
- Cache indexed with signed int cast of norm byte (should be `& 0xFF`)
- IDF using `docCount - docFreq` without `+ 0.5`

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/BM25Similarity.hpp cpp-common/lucene/BM25Similarity.cpp \
        cpp-common/lucene/test_bm25_similarity_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: BM25Similarity + BM25Scorer (byte-identical formula vs Java)"
```

---

## Task 5: `IndexReader` abstract

**Files:**
- Create: `cpp-lusearch/IndexReader.hpp`
- Create: `cpp-lusearch/IndexReader.cpp`
- Modify: `cpp-lusearch/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/IndexReader.java`

Lucene's `IndexReader` is a vast interface (30+ methods). For Phase β we port only the surface `IndexSearcher` needs for BM25 scoring:
- `numDocs()` — live docs count (we have no deletions; same as maxDoc)
- `maxDoc()` — total doc slots including deleted
- `docFreq(Term)` — how many docs contain a term
- `totalTermFreq(Term)` — sum of `freq` for a term across all docs
- `close()` — no-op for our in-memory reader

Cold methods (`document()`, `getTermVectors()`, `termVectors()`, etc.) are NOT declared on the abstract base — if Phase γ needs them, it promotes them.

- [ ] **Step 1: Write `IndexReader.hpp`**

Create `cpp-lusearch/IndexReader.hpp`:

```cpp
#ifndef CPP_LUSEARCH_INDEX_READER_HPP
#define CPP_LUSEARCH_INDEX_READER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexReader,
// narrowed to what cpp-lusearch's search path needs (per REACHABLE_SET.md).

#include "Term.hpp"
#include <cstdint>
#include <memory>

namespace cpplusearch {

class IndexReader {
public:
    virtual ~IndexReader() = default;

    // Number of undeleted docs. cpp-lusearch has no deletions, so == maxDoc().
    virtual int numDocs() const = 0;

    // Total doc slots (including deleted in a fuller Lucene; same as numDocs for us).
    virtual int maxDoc() const = 0;

    // Number of docs containing the given term.
    virtual int64_t docFreq(const lucene::Term& term) const = 0;

    // Sum of term_freq for term across all docs.
    virtual int64_t totalTermFreq(const lucene::Term& term) const = 0;

    // No-op for in-memory readers; virtual for future file-backed impls.
    virtual void close() {}
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 2: Write `IndexReader.cpp`** (empty — purely abstract)

```cpp
#include "IndexReader.hpp"

// IndexReader is pure abstract. This .cpp exists so CMake can create a
// library other components can depend on.
namespace cpplusearch {
// Intentionally empty.
}
```

- [ ] **Step 3: Add library target to CMakeLists**

Append to `cpp-lusearch/CMakeLists.txt`:

```cmake
# IndexReader abstract — narrowed to Phase β/γ search-path surface.
add_library(cpp_lusearch_index_reader STATIC IndexReader.cpp)
target_include_directories(cpp_lusearch_index_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_index_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_index_reader PUBLIC cpp_common_lucene_term)
```

- [ ] **Step 4: Build**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_lusearch_index_reader 2>&1 | tail -5
```

Expected: `Built target cpp_lusearch_index_reader` clean.

- [ ] **Step 5: Commit**

```bash
git add cpp-lusearch/IndexReader.hpp cpp-lusearch/IndexReader.cpp \
        cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: IndexReader abstract (Phase β search surface)"
```

---

## Task 6: `LeafReader` abstract + `SegmentReader` concrete

**Files:**
- Create: `cpp-lusearch/LeafReader.hpp`
- Create: `cpp-lusearch/LeafReader.cpp`
- Create: `cpp-lusearch/SegmentReader.hpp`
- Create: `cpp-lusearch/SegmentReader.cpp`
- Create: `cpp-lusearch/test_segment_reader_main.cpp`
- Modify: `cpp-lusearch/CMakeLists.txt`

**Java source:**
- `org.apache.lucene.index.LeafReader` — narrower `IndexReader` for a single segment
- `org.apache.lucene.index.SegmentReader` — concrete `LeafReader` for a single on-disk segment

cpp-lusearch's `SegmentReader` wraps a Phase-α `SimplifiedInvIndex` into a `LeafReader`. Since c-luindex's format has exactly one "segment" (flat file), we don't need the multi-segment composite reader (Lucene's `DirectoryReader`) — `SegmentReader` IS the reader. Phase γ's `IndexSearcher` takes any `IndexReader`, so this works.

`LeafReader` adds per-field `Terms` accessor on top of `IndexReader`. For Phase β, we assume a single "body" field (that's what c-luindex writes).

- [ ] **Step 1: Write `LeafReader.hpp`**

Create `cpp-lusearch/LeafReader.hpp`:

```cpp
#ifndef CPP_LUSEARCH_LEAF_READER_HPP
#define CPP_LUSEARCH_LEAF_READER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.LeafReader.
// Abstract — a single segment's IndexReader. SegmentReader is the concrete.

#include "IndexReader.hpp"
#include "Terms.hpp"
#include <memory>
#include <string>

namespace cpplusearch {

class LeafReader : public IndexReader {
public:
    // Per-field Terms accessor. Returns nullptr if the field isn't indexed.
    virtual std::shared_ptr<Terms> terms(const std::string& field) const = 0;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 2: Write `LeafReader.cpp`** (empty)

```cpp
#include "LeafReader.hpp"

namespace cpplusearch {
// LeafReader is pure abstract.
}
```

- [ ] **Step 3: Write `SegmentReader.hpp`**

Create `cpp-lusearch/SegmentReader.hpp`:

```cpp
#ifndef CPP_LUSEARCH_SEGMENT_READER_HPP
#define CPP_LUSEARCH_SEGMENT_READER_HPP

// Concrete LeafReader backed by SimplifiedInvIndex. One "segment" == one
// c-luindex binary index.

#include "LeafReader.hpp"
#include "SimplifiedInvIndex.hpp"
#include <memory>
#include <string>

namespace cpplusearch {

class SegmentReader : public LeafReader {
public:
    explicit SegmentReader(std::shared_ptr<SimplifiedInvIndex> idx);

    int numDocs() const override;
    int maxDoc() const override;
    int64_t docFreq(const lucene::Term& term) const override;
    int64_t totalTermFreq(const lucene::Term& term) const override;
    std::shared_ptr<Terms> terms(const std::string& field) const override;

    // Accessor for the underlying index — useful for CollectionStatistics
    // construction in IndexSearcher (Phase γ).
    const SimplifiedInvIndex& rawIndex() const { return *idx_; }

    // Norm byte for a given doc_id (for BM25 scoring).
    // Returns 0 if norms.bin was absent or doc_id is out of range.
    uint8_t normForDoc(int docId) const;

private:
    std::shared_ptr<SimplifiedInvIndex> idx_;
    std::shared_ptr<Terms> terms_cached_;  // single shared Terms instance
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 4: Implement `SegmentReader.cpp`**

```cpp
#include "SegmentReader.hpp"

namespace cpplusearch {

SegmentReader::SegmentReader(std::shared_ptr<SimplifiedInvIndex> idx)
    : idx_(std::move(idx)),
      terms_cached_(std::make_shared<SimplifiedInvIndexTerms>(idx_)) {}

int SegmentReader::numDocs() const { return idx_->numDocs(); }
int SegmentReader::maxDoc() const  { return idx_->numDocs(); }

int64_t SegmentReader::docFreq(const lucene::Term& term) const {
    if (!term.bytes) return 0;
    const TermEntry* e = idx_->lookup(*term.bytes);
    return e ? static_cast<int64_t>(e->postings.size()) : 0;
}

int64_t SegmentReader::totalTermFreq(const lucene::Term& term) const {
    if (!term.bytes) return 0;
    const TermEntry* e = idx_->lookup(*term.bytes);
    if (!e) return 0;
    int64_t sum = 0;
    for (const auto& p : e->postings) sum += p.termFreq;
    return sum;
}

std::shared_ptr<Terms> SegmentReader::terms(const std::string& field) const {
    // c-luindex's simplified format is single-field ("body"). Return the
    // same Terms for any field name — but nullptr for an obviously empty
    // field to match Lucene's contract.
    (void)field;
    return terms_cached_;
}

uint8_t SegmentReader::normForDoc(int docId) const {
    const auto* norms = idx_->norms();
    if (!norms) return 0;
    if (docId < 0 || docId >= static_cast<int>(norms->size())) return 0;
    return (*norms)[static_cast<std::size_t>(docId)];
}

}  // namespace cpplusearch
```

- [ ] **Step 5: Write the test**

Create `cpp-lusearch/test_segment_reader_main.cpp`:

```cpp
#include "SegmentReader.hpp"
#include "SimplifiedInvIndex.hpp"
#include "Terms.hpp"
#include "PostingsEnum.hpp"
#include "BytesRef.hpp"
#include "Term.hpp"
#include <cstdio>
#include <filesystem>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    std::string index_dir = "../c-luindex/index";
    if (!std::filesystem::exists(index_dir + "/index.bin")) {
        std::fprintf(stderr, "SKIP: c-luindex small index not found\n");
        return 0;
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(index_dir);
    auto reader = std::make_shared<cpplusearch::SegmentReader>(idx);

    CHECK(reader->numDocs() == idx->numDocs());
    CHECK(reader->maxDoc() == idx->numDocs());

    // Virtual dispatch through IndexReader base.
    std::shared_ptr<cpplusearch::IndexReader> base = reader;
    CHECK(base->numDocs() == idx->numDocs());

    // docFreq + totalTermFreq for a known term ('anarchism' → 41 postings from Phase α).
    lucene::Term t("body", "anarchism");
    int64_t df = reader->docFreq(t);
    int64_t ttf = reader->totalTermFreq(t);
    std::fprintf(stderr, "docFreq('anarchism') = %lld, totalTermFreq = %lld\n",
                 static_cast<long long>(df), static_cast<long long>(ttf));
    if (df > 0) {
        // Real-data case: TTF should be ≥ docFreq (each doc contributes ≥ 1).
        CHECK(ttf >= df);
    }

    // Unknown term returns 0.
    lucene::Term miss("body", "zzzz_definitely_not_a_real_term_qqq");
    CHECK(reader->docFreq(miss) == 0);
    CHECK(reader->totalTermFreq(miss) == 0);

    // terms("body") returns the cached Terms instance.
    auto t1 = reader->terms("body");
    auto t2 = reader->terms("body");
    CHECK(t1 != nullptr);
    CHECK(t1.get() == t2.get());  // cached

    // normForDoc returns the encoded byte (should be within the norms buffer).
    uint8_t n0 = reader->normForDoc(0);
    std::fprintf(stderr, "norm for doc 0 = %u\n", static_cast<unsigned>(n0));
    // No assertion on the value itself — depends on corpus — but must not crash.

    // Out-of-range doc_id returns 0 (sentinel).
    CHECK(reader->normForDoc(-1) == 0);
    CHECK(reader->normForDoc(999999999) == 0);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 6: Add targets to CMakeLists**

Append to `cpp-lusearch/CMakeLists.txt`:

```cmake
# LeafReader abstract + SegmentReader concrete (wraps SimplifiedInvIndex).
add_library(cpp_lusearch_leaf_reader STATIC LeafReader.cpp)
target_include_directories(cpp_lusearch_leaf_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_leaf_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_leaf_reader PUBLIC
    cpp_lusearch_index_reader cpp_lusearch_terms)

add_library(cpp_lusearch_segment_reader STATIC SegmentReader.cpp)
target_include_directories(cpp_lusearch_segment_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_segment_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_segment_reader PUBLIC
    cpp_lusearch_leaf_reader cpp_lusearch_invindex)

add_executable(cpp_lusearch_test_segment_reader test_segment_reader_main.cpp)
target_link_libraries(cpp_lusearch_test_segment_reader PRIVATE
    cpp_lusearch_segment_reader cpp_lusearch_postings_enum)
target_compile_options(cpp_lusearch_test_segment_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
set_target_properties(cpp_lusearch_test_segment_reader PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME cpp_lusearch_segment_reader
         COMMAND cpp_lusearch_test_segment_reader
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_segment_reader PROPERTIES LABELS "unit")
```

- [ ] **Step 7: Build and run**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_lusearch_test_segment_reader 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_lusearch_segment_reader --output-on-failure
```

Expected: test passes. With c-luindex's real small index, `docFreq('anarchism')` prints 41 (matches Phase α Task 8's observation).

- [ ] **Step 8: Commit**

```bash
git add cpp-lusearch/LeafReader.hpp cpp-lusearch/LeafReader.cpp \
        cpp-lusearch/SegmentReader.hpp cpp-lusearch/SegmentReader.cpp \
        cpp-lusearch/test_segment_reader_main.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: LeafReader + SegmentReader (SimplifiedInvIndex as Lucene reader)"
```

---

## Task 7: BM25 scoring in `main.cpp`

**Files:**
- Modify: `cpp-lusearch/main.cpp` (extend Phase α smoke test)
- Modify: `cpp-lusearch/CMakeLists.txt` (add Phase β libs to `cpp_lusearch` link)

Extend the smoke test to: load the index, build a `SegmentReader`, construct a `BM25Similarity`, build a `BM25Scorer` for a known term, walk the term's postings, score each doc, print a few scores + doc_ids.

This doesn't yet produce the `lusearch.out0` TSV that Phase δ validates — that wiring is Phase γ/δ's job. Phase β just proves the scoring pipeline works end-to-end.

- [ ] **Step 1: Overwrite `main.cpp`**

Use `Write` (not Edit) — this replaces the Phase α smoke test entirely with the Phase β version.

Create `cpp-lusearch/main.cpp`:

```cpp
#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include "SimplifiedInvIndex.hpp"
#include "Terms.hpp"
#include "PostingsEnum.hpp"
#include "SegmentReader.hpp"
#include "BytesRef.hpp"
#include "Term.hpp"
#include "BM25Similarity.hpp"
#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

// Phase β: foundation + scoring. Loads a c-luindex index, builds a
// SegmentReader + BM25Similarity, scores a sample term's postings,
// prints top few scores. Phase γ adds Query + QueryParser + IndexSearcher
// on top so multi-term boolean queries work. Phase δ produces the
// DaCapo-style TSV output and hooks into the equivalence gate.

static const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "../c-luindex/index";
    if (!std::strcmp(size, "default")) return "../c-luindex/index-default";
    if (!std::strcmp(size, "large"))   return "../c-luindex/index-large";
    return nullptr;
}

int main(int argc, char** argv) {
    bench::Args args;
    int rc = bench::parse_args(argc, argv, args, preset_to_path, "scratch/lusearch.out");
    if (rc != 0) return rc;

    track_allocs = args.alloc_stats ? 1 : 0;

    std::fprintf(stderr, "cpp-lusearch Phase β: loading index from %s\n", args.input);

    std::shared_ptr<cpplusearch::SimplifiedInvIndex> idx;
    try {
        idx = cpplusearch::SimplifiedInvIndex::load(args.input);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Failed to load index: %s\n", e.what());
        return 1;
    }

    std::fprintf(stderr,
        "  num_terms=%d  num_docs=%d  sumTTF=%lld  avgDocLength=%.2f  norms=%s\n",
        idx->numTerms(), idx->numDocs(),
        static_cast<long long>(idx->sumTotalTermFreq()),
        idx->avgDocLength(),
        idx->norms() ? "present" : "absent");

    auto reader = std::make_shared<cpplusearch::SegmentReader>(idx);

    // Build CollectionStatistics once for the "body" field.
    lucene::CollectionStatistics colStats(
        "body",
        reader->maxDoc(),
        reader->numDocs(),
        idx->sumTotalTermFreq(),
        0  // sumDocFreq — not tracked by c-luindex; 0 is safe for BM25
    );

    // Configure BM25 with defaults.
    auto sim = std::make_shared<lucene::BM25Similarity>();

    // Pick a real term from the index to score. Scan for the first term with ≥ 5 postings.
    const cpplusearch::TermEntry* sample = nullptr;
    for (const auto& te : idx->allTerms()) {
        if (te.postings.size() >= 5) { sample = &te; break; }
    }
    if (!sample) {
        std::fprintf(stderr, "  no term with >= 5 postings found; skipping scoring\n");
    } else {
        std::string term_str = sample->term->utf8ToString();
        lucene::Term lucene_term("body", sample->term);
        int64_t df = reader->docFreq(lucene_term);
        int64_t ttf = reader->totalTermFreq(lucene_term);
        std::fprintf(stderr,
            "  scoring term \"%s\": docFreq=%lld totalTermFreq=%lld\n",
            term_str.c_str(),
            static_cast<long long>(df), static_cast<long long>(ttf));

        std::vector<lucene::TermStatistics> termStats;
        termStats.emplace_back(sample->term, df, ttf);

        auto scorer = sim->scorer(/*boost*/ 1.0f, colStats, termStats);

        // Walk the first 5 postings; print (doc_id, freq, norm, score).
        auto pe = std::make_shared<cpplusearch::SimplifiedInvIndexPostingsEnum>(sample);
        std::fprintf(stderr, "  top 5 postings:\n");
        int shown = 0;
        while (pe->nextDoc() != cpplusearch::PostingsEnum::NO_MORE_DOCS && shown < 5) {
            int doc = pe->docId();
            int freq = pe->freq();
            uint8_t norm = reader->normForDoc(doc);
            float score = scorer->score(static_cast<float>(freq),
                                        static_cast<int64_t>(norm));
            std::fprintf(stderr, "    doc=%d freq=%d norm=%u score=%.4f\n",
                         doc, freq, static_cast<unsigned>(norm), score);
            shown++;
        }
    }

    std::fprintf(stderr,
        "cpp-lusearch Phase β: scoring pipeline OK.\n"
        "  Phase γ adds Query + QueryParser + IndexSearcher.\n"
        "  Phase δ produces the DaCapo TSV output and unskips pytest equivalence.\n");

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

- [ ] **Step 2: Update CMakeLists link line**

Find the Phase α `target_link_libraries(cpp_lusearch PRIVATE ...)` block and the matching allocator-variant loop. Add the Phase β libs:

In `cpp-lusearch/CMakeLists.txt`, locate:

```cmake
target_link_libraries(cpp_lusearch PRIVATE
    cpp_lusearch_terms cpp_lusearch_postings_enum cpp_lusearch_invindex
    cpp_common_lucene_term cpp_common_lucene_bytesref)
```

Change to:

```cmake
target_link_libraries(cpp_lusearch PRIVATE
    cpp_lusearch_terms cpp_lusearch_postings_enum cpp_lusearch_invindex
    cpp_lusearch_segment_reader cpp_lusearch_leaf_reader cpp_lusearch_index_reader
    cpp_common_lucene_term cpp_common_lucene_bytesref
    cpp_common_lucene_bm25 cpp_common_lucene_similarity
    cpp_common_lucene_sim_scorer cpp_common_lucene_small_float)
```

Also update the allocator-variant loop to add the same libs.

- [ ] **Step 3: Build and smoke-test**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_lusearch 2>&1 | tail -5

bin=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/cpp_lusearch
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
"$bin" -s small 2>&1 | head -25
```

Expected output:

```
cpp-lusearch Phase β: loading index from ../c-luindex/index
  num_terms=505444  num_docs=6000  sumTTF=13392584  avgDocLength=2232.10  norms=present
  scoring term "<word>": docFreq=<N> totalTermFreq=<M>
  top 5 postings:
    doc=<d> freq=<f> norm=<n> score=<s>
    ...
cpp-lusearch Phase β: scoring pipeline OK.
```

Scores should be positive and in a reasonable range (typically < 20). If any score is negative, NaN, or > 100, re-check the BM25 formula.

- [ ] **Step 4: Commit**

```bash
git add cpp-lusearch/main.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: Phase β main.cpp — BM25 scoring smoke test"
```

---

## Task 8: Phase β final verification

**Files:** no changes — verification only.

- [ ] **Step 1: Clean rebuild**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -3
cmake --build build -j --target \
    cpp_common_test_alloc_track cpp_common_test_mallinfo_check cpp_common_test_bench_driver \
    cpp_common_lucene_test_bytesref cpp_common_lucene_test_intsref \
    cpp_common_lucene_test_term cpp_common_lucene_test_priority_queue \
    cpp_common_lucene_test_small_float cpp_common_lucene_test_statistics \
    cpp_common_lucene_test_bm25 \
    cpp_lusearch_test_simplified_invindex cpp_lusearch_test_terms cpp_lusearch_test_postings_enum \
    cpp_lusearch_test_segment_reader \
    cpp_lusearch \
    biojava_a1 biojava_a3 \
    cpp_biojava_a1_test_fasta cpp_biojava_a1_test_properties cpp_biojava_a1_test_formatter \
    cpp_biojava_a3_test_compound_interning \
    2>&1 | tail -10
```

Expected: all targets build clean, no warnings from Phase β files.

- [ ] **Step 2: Run full cpp-* ctest**

```bash
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R 'cpp_' --output-on-failure 2>&1 | tail -25
```

Expected: 17 tests pass (3 cpp_common + 7 cpp_common_lucene + 4 cpp_lusearch + 3 cpp_biojava_a1 + 1 cpp_biojava_a3_compound_interning).

- [ ] **Step 3: Smoke test the binary**

```bash
bin=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/cpp_lusearch
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
"$bin" -s small 2>&1
echo "---"
"$bin" -s small --alloc-stats 2>&1 | tail -20
```

Expected: binary prints index stats, scored term stats, 5 postings with BM25 scores, and alloc summary.

- [ ] **Step 4: Verify pytest equivalence still skips**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
pytest -q test_lusearch_equivalence.py 2>&1 | tail -3
```

Expected: `12 skipped, 0 failed` — Phase δ unskips this later.

- [ ] **Step 5: Git log summary**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
git log --oneline 3d1393a..HEAD
```

Expected: 7 commits from Tasks 1–7.

---

## Self-review — spec coverage

- **Design brief §9 Phase 3 (IndexReader hierarchy):** Tasks 5 + 6. `DirectoryReader` + `StandardDirectoryReader` not ported — c-luindex produces a single "segment" and `SegmentReader` is sufficient for our reader contract. If Phase γ's `IndexSearcher` needs a multi-segment composite, we add it then.
- **Design brief §9 Phase 4 (Similarity + BM25):** Tasks 1 (SmallFloat) + 2 (stats) + 3 (Similarity abstract) + 4 (BM25 concrete). Full coverage.
- **PORT_POLICY.md — hot methods ported fully, cold stubbed:** BM25 scoring (fully ported), IndexReader methods limited to hot surface, `explain()` / `document()` / other cold methods NOT declared on the abstract base — consistent with Rule 4 (not in REACHABLE_SET.md → skip).
- **Byte-identical Java match for norms/BM25:** Task 1 SmallFloat transliterated from c-lusearch/norms.c (proven byte-identical). Task 4 BM25 formula transliterated from c-lusearch/searcher.c (proven byte-identical). Phase δ's equivalence test will confirm.

## Self-review — placeholder scan

- No TBD/TODO. Every step has exact code or exact commands.
- Task 5 Step 2 has an "empty" .cpp — that's intentional (pure abstract base; exists so CMake can build a library target that other components link against). Same for Task 3 Step 2.

## Self-review — type consistency

- `namespace lucene` for pure Lucene mirror classes in `cpp-common/lucene/`.
- `namespace cpplusearch` for cpp-lusearch-local classes (IndexReader, LeafReader, SegmentReader).
- `int64_t` for norm in SimScorer signature (matches Java `long norm`).
- `int64_t` for docFreq/totalTermFreq (matches Java long).
- `std::array<float, 256>` for BM25 norm cache — fixed size, stack-friendly when copied into scorer.

## Open items intentionally deferred past Phase β

- **`DirectoryReader` / `StandardDirectoryReader`** — not needed; SegmentReader is the only concrete.
- **`FilterLeafReader`, `CodecReader`** — not reached by the search path.
- **`FieldInfos`, `FieldInfo`** — Phase γ may need when IndexSearcher collects field stats.
- **`document()` / stored field retrieval** — not needed for (rank, doc_id, score) output.
- **`explain()`** — Lucene's scoring explanation; cold in our profile, Rule 4.
- **Multi-term boost** — Phase γ's multi-term query support will build on TermStatistics vector already in the Similarity signature.
