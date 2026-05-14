# cpp-lusearch Phase α — Foundation Layer Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the shared Lucene primitives (`cpp-common/lucene/`) and the simplified inverted-index reader (`cpp-lusearch/SimplifiedInvIndex`) — everything that sits below the search pipeline. Combines design-brief §9 Phase 1 + Phase 2 into one plan.

**Architecture:** C++17 / `shared_ptr` mirror of Lucene 9.7.0 classes reachable from DaCapo lusearch default (per `REACHABLE_SET.md`). Lucene 9.7.0 Java source is vendored into `cpp-lusearch/upstream/` as a read-only reference for hot-method transliteration. The simplified inverted-index reader is a C++ port of `c-lusearch/index_reader.c`, wrapped in Lucene-shaped `Terms` + `PostingsEnum` classes (L3 below-codec boundary). No Lucene codec classes are ported. Stored fields are NOT in Phase α scope — the `test_lusearch_equivalence.py` correctness gate compares `(rank, doc_id, score)` tuples, which need only postings + scoring. Phase β adds `IndexReader` hierarchy + BM25 scoring.

**Tech Stack:** C++17, CMake 3.16+, ctest. Existing `cpp-common/alloc_track`, `cpp-common/mallinfo_check`, `cpp-common/bench_driver`. Lucene 9.7.0 source as reference (not compiled).

**Reference files:**
- `docs/superpowers/specs/2026-04-23-cpp-lusearch-design.md` — §7 fidelity rules, §8 repo layout
- `cpp-lusearch/REACHABLE_SET.md` — empirical scope (88 hot classes, 29 hot methods ≥10 samples)
- `cpp-lusearch/PORT_POLICY.md` — hot-full / cold-stub policy (10-sample threshold)
- `cpp-lusearch/INDEX_FORMAT.md` — binary format spec
- `c-lusearch/index_reader.c` — C reader to transliterate
- `cpp-biojava/a3/` — A3-style pattern reference
- `cpp-common/CMakeLists.txt` — add_library pattern
- `cpp-lusearch/upstream/lucene-9.7.0/` — vendored Lucene Java source (created in Task 1)

---

## File structure after this plan

**Created in `cpp-common/lucene/`:**
- `CMakeLists.txt` (populated)
- `BytesRef.{hpp,cpp}` + `test_bytesref_main.cpp`
- `IntsRef.{hpp,cpp}` + `test_intsref_main.cpp`
- `Term.{hpp,cpp}` + `test_term_main.cpp`
- `PriorityQueue.hpp` (header-only templated; no .cpp) + `test_priority_queue_main.cpp`

**Created in `cpp-lusearch/`:**
- `upstream/README.md` + `upstream/lucene-9.7.0/…` (vendored Java source)
- `SimplifiedInvIndex.{hpp,cpp}` + `test_simplified_invindex_main.cpp`
- `Terms.{hpp,cpp}` + `test_terms_main.cpp`
- `PostingsEnum.{hpp,cpp}` + `test_postings_enum_main.cpp`
- Updated `main.cpp` (smoke test: load index, enumerate terms, walk postings)
- Updated `CMakeLists.txt` (link + build new sources)

**Modified:**
- `cpp-lusearch/CMakeLists.txt` — new targets
- `cpp-common/lucene/CMakeLists.txt` — populated (was placeholder)
- `.gitignore` if needed for upstream/ extraction artifacts

**Not in Phase α (deferred):**
- `Document`, `Field` (no stored-field retrieval in Phase α; Phase β if needed)
- `IntsRef` fully implemented if no Phase α class needs it (stub if unreached)
- `ArrayUtil`, `UnicodeUtil`, `BytesRefBuilder` (add lazily if a Phase α class needs them)
- Any `IndexReader` / `Similarity` / `Query` class — Phase β and γ

---

## Task 1: Vendor Lucene 9.7.0 source + populate `cpp-common/lucene/CMakeLists.txt`

**Files:**
- Create: `cpp-lusearch/upstream/README.md`
- Create: `cpp-lusearch/upstream/lucene-9.7.0/` (extracted source tree — large; see Step 2 gitignore decision)
- Create: `cpp-lusearch/upstream/.gitignore`
- Create: `cpp-lusearch/upstream/LICENSE`
- Modify: `cpp-common/lucene/CMakeLists.txt` (currently placeholder comments; populate shared-warnings and get ready for Task 2)

- [ ] **Step 1: Download Lucene 9.7.0 source tarball**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
mkdir -p cpp-lusearch/upstream
cd cpp-lusearch/upstream
curl -L -o lucene-9.7.0-src.tgz \
  https://archive.apache.org/dist/lucene/java/9.7.0/lucene-9.7.0-src.tgz
shasum -a 256 lucene-9.7.0-src.tgz > lucene-9.7.0-src.tgz.sha256
cat lucene-9.7.0-src.tgz.sha256
```

Expected SHA-256 (for verification by implementer; if the download doesn't match, stop): confirm the SHA against the one Apache publishes at https://archive.apache.org/dist/lucene/java/9.7.0/lucene-9.7.0-src.tgz.sha512 (they publish sha512 + sha256 alongside the tarball). If Apache only publishes sha512, compute sha512 instead and pin that.

- [ ] **Step 2: Extract + decide on git tracking**

```bash
tar xzf lucene-9.7.0-src.tgz
ls lucene-9.7.0/
```

Expected: top-level dir `lucene-9.7.0/` with `lucene/core/src/java/org/apache/lucene/...` inside. Source tree is ~150 MB unpacked.

Decision: **do NOT check the extracted tree into git.** It's large, licensed under Apache 2.0 (already satisfied by checking in LICENSE + README.md pointer), and regeneratable from the tarball. Check the tarball itself in only if < 10MB — otherwise gitignore the tarball too and rely on the README's download instructions.

```bash
du -sh lucene-9.7.0-src.tgz lucene-9.7.0/
```

If tarball is > 10MB, gitignore both. Otherwise check in tarball only.

Write `cpp-lusearch/upstream/.gitignore`:

```
# Vendored Lucene source — regenerated from the tarball. See README.md.
lucene-9.7.0/
lucene-9.7.0-src.tgz
lucene-9.7.0-src.tgz.sha256
```

(Adjust: if tarball was small enough to check in, remove that line from `.gitignore`.)

- [ ] **Step 3: Copy Lucene's LICENSE and write README.md**

```bash
cp /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/upstream/lucene-9.7.0/LICENSE.txt \
   /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/upstream/LICENSE
```

Create `cpp-lusearch/upstream/README.md`:

````markdown
# Vendored Apache Lucene 9.7.0 Source (Reference Only)

This directory holds Apache Lucene 9.7.0 source as a **read-only reference** for transliterating hot Java methods into C++ (`cpp-lusearch/`). The Lucene source is NOT compiled or linked — it's used the way a developer uses documentation.

## Version + provenance

- Version: **9.7.0** (DaCapo 23.11 ships `lucene-core-9.7.0-SNAPSHOT.jar`; 9.7.0 release is the closest stable source match)
- Source: `https://archive.apache.org/dist/lucene/java/9.7.0/lucene-9.7.0-src.tgz`
- Tarball SHA-256: see `lucene-9.7.0-src.tgz.sha256` after download
- License: Apache License 2.0 (see `LICENSE`)

## Regenerating the source tree

```bash
cd cpp-lusearch/upstream
curl -L -o lucene-9.7.0-src.tgz https://archive.apache.org/dist/lucene/java/9.7.0/lucene-9.7.0-src.tgz
shasum -a 256 lucene-9.7.0-src.tgz  # verify against lucene-9.7.0-src.tgz.sha256 or Apache's published hash
tar xzf lucene-9.7.0-src.tgz
```

## Where the classes we port live

Most of Phase α's classes come from `lucene-9.7.0/lucene/core/src/java/`:

| Class | Source file |
|---|---|
| `BytesRef` | `org/apache/lucene/util/BytesRef.java` |
| `IntsRef` | `org/apache/lucene/util/IntsRef.java` |
| `Term` | `org/apache/lucene/index/Term.java` |
| `PriorityQueue` | `org/apache/lucene/util/PriorityQueue.java` |
| `Terms` | `org/apache/lucene/index/Terms.java` |
| `PostingsEnum` | `org/apache/lucene/index/PostingsEnum.java` |

Phase β and γ add IndexReader, Similarity, Query, QueryParser, Scorer — paths documented when those phases start.

## Port policy

Per `../PORT_POLICY.md`: hot methods (≥10 JFR execution samples from DaCapo lusearch default) get full ports; cold methods on hot classes get minimal stubs; classes not in `../REACHABLE_SET.md` are skipped.

## Attribution

Each C++ file that transliterates a Lucene Java method includes a header comment:

```cpp
// Algorithm transliterated from Apache Lucene 9.7.0,
//   <relative/path/to/File.java>
// Original: (c) The Apache Software Foundation. Apache License 2.0.
```
````

- [ ] **Step 4: Populate `cpp-common/lucene/CMakeLists.txt`**

Replace the placeholder-only content from Phase 0 Task 10 with a real CMakeLists.txt that Task 2 can append to:

```cmake
# cpp-common/lucene — shared Lucene class graph used by cpp-lusearch
# (and later, cpp-luindex if pursued). Library targets here are linked by
# cpp-lusearch and cpp-common tests.

set(CPP_COMMON_LUCENE_WARNINGS ${CPP_COMMON_WARNINGS})

# Phase α adds: BytesRef, IntsRef, Term, PriorityQueue (header-only).
# Phase β adds: IndexReader, Similarity, BM25 etc.
# Phase γ adds: Query, QueryParser, IndexSearcher etc.
#
# Each class gets its own add_library + test target below. Keeping them
# separate for now; we can consolidate into a single cpp_common_lucene
# archive once Phase α is complete and the graph stabilizes.
```

`CPP_COMMON_WARNINGS` is defined in `cpp-common/CMakeLists.txt` (parent scope). The `set(CPP_COMMON_LUCENE_WARNINGS ${CPP_COMMON_WARNINGS})` captures it locally so Tasks 2–5 can reference a shorter name. If the parent variable isn't visible (CMake scoping quirk), fix it by explicitly passing `-Wall -Wextra -Wpedantic -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual` here.

- [ ] **Step 5: Verify CMake still configures cleanly**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -5
```

Expected: `-- Generating done` with no warnings.

- [ ] **Step 6: Commit**

Figure out based on Step 2's decision what to stage:

```bash
# If tarball was small enough to commit:
git add cpp-lusearch/upstream/README.md cpp-lusearch/upstream/LICENSE \
        cpp-lusearch/upstream/.gitignore \
        cpp-lusearch/upstream/lucene-9.7.0-src.tgz \
        cpp-lusearch/upstream/lucene-9.7.0-src.tgz.sha256 \
        cpp-common/lucene/CMakeLists.txt

# If tarball was too big:
git add cpp-lusearch/upstream/README.md cpp-lusearch/upstream/LICENSE \
        cpp-lusearch/upstream/.gitignore \
        cpp-common/lucene/CMakeLists.txt
```

Commit:

```bash
git commit -m "cpp-lusearch: vendor Lucene 9.7.0 source as reference (upstream/)"
```

---

## Task 2: `BytesRef`

**Files:**
- Create: `cpp-common/lucene/BytesRef.hpp`
- Create: `cpp-common/lucene/BytesRef.cpp`
- Create: `cpp-common/lucene/test_bytesref_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/BytesRef.java`

`BytesRef` is a byte-slice reference: `(bytes, offset, length)`. Lucene uses it pervasively for term bytes, stored field bytes, etc. It's a hot class in the samples (transitively — `BytesRef` methods are called from TermScorer and SegmentTermsEnum).

**Public interface (minimum for Phase α):**

```cpp
class BytesRef {
public:
    std::vector<uint8_t> bytes;   // owned storage
    int offset;                    // start of slice within bytes
    int length;                    // slice length

    BytesRef();                                              // empty
    explicit BytesRef(int capacity);                         // reserves capacity
    BytesRef(const std::vector<uint8_t>& b);                 // wrap (copies)
    BytesRef(const std::vector<uint8_t>& b, int off, int len);
    BytesRef(const std::string& utf8);                       // from UTF-8 string

    bool bytesEquals(const BytesRef& other) const;
    int  compareTo(const BytesRef& other) const;             // byte-wise lexicographic
    std::size_t hashCode() const;                            // FNV or similar; match Java's for determinism if possible
    std::string utf8ToString() const;                        // for debugging + result-text display
};
```

**Java methods to port (hot per PORT_POLICY):** `equals`, `compareTo`, `bytesEquals`. Constructor variants as above.

**Java methods to stub (cold):** `deepCopyOf`, `utf8ToString`-with-fancy-escaping, `toString` verbose form. Stub = Java's default behavior, no throw.

**Ownership model:** Java's `BytesRef` aliases an external `byte[]`. The C++ equivalent **owns** its `std::vector<uint8_t>` in Phase α — simpler, and the allocation traffic is still faithful because Lucene's aliasing is an optimization, not a semantic. Phase β can revisit if measurement shows otherwise.

- [ ] **Step 1: Write failing test**

Create `cpp-common/lucene/test_bytesref_main.cpp`:

```cpp
#include "BytesRef.hpp"
#include <cstdio>
#include <cstring>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Default ctor is empty
    {
        lucene::BytesRef b;
        CHECK(b.length == 0);
        CHECK(b.offset == 0);
    }
    // From UTF-8 string
    {
        lucene::BytesRef b("hello");
        CHECK(b.length == 5);
        CHECK(b.offset == 0);
        CHECK(b.bytes[0] == 'h');
        CHECK(b.utf8ToString() == "hello");
    }
    // bytesEquals
    {
        lucene::BytesRef a("abc"), b("abc"), c("abd");
        CHECK(a.bytesEquals(b));
        CHECK(!a.bytesEquals(c));
    }
    // compareTo (byte-wise lexicographic)
    {
        lucene::BytesRef a("abc"), b("abd"), c("abc");
        CHECK(a.compareTo(b) < 0);
        CHECK(b.compareTo(a) > 0);
        CHECK(a.compareTo(c) == 0);
    }
    // shared_ptr usage (Phase α uses shared_ptr on heap)
    {
        auto sp = std::make_shared<lucene::BytesRef>("lucene");
        CHECK(sp->length == 6);
    }
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write declarations**

Create `cpp-common/lucene/BytesRef.hpp`:

```cpp
#ifndef CPP_COMMON_LUCENE_BYTESREF_HPP
#define CPP_COMMON_LUCENE_BYTESREF_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/BytesRef.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lucene {

class BytesRef {
public:
    std::vector<uint8_t> bytes;
    int offset;
    int length;

    BytesRef();
    explicit BytesRef(int capacity);
    BytesRef(const std::vector<uint8_t>& b);
    BytesRef(const std::vector<uint8_t>& b, int off, int len);
    explicit BytesRef(const std::string& utf8);

    bool bytesEquals(const BytesRef& other) const;
    int  compareTo(const BytesRef& other) const;
    std::size_t hashCode() const;
    std::string utf8ToString() const;
};

}  // namespace lucene

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-common/lucene/BytesRef.cpp`:

```cpp
#include "BytesRef.hpp"
#include <cstring>

namespace lucene {

BytesRef::BytesRef() : offset(0), length(0) {}

BytesRef::BytesRef(int capacity) : bytes(static_cast<std::size_t>(capacity), 0),
                                    offset(0), length(0) {}

BytesRef::BytesRef(const std::vector<uint8_t>& b)
    : bytes(b), offset(0), length(static_cast<int>(b.size())) {}

BytesRef::BytesRef(const std::vector<uint8_t>& b, int off, int len)
    : bytes(b), offset(off), length(len) {}

BytesRef::BytesRef(const std::string& utf8)
    : bytes(utf8.begin(), utf8.end()), offset(0),
      length(static_cast<int>(utf8.size())) {}

bool BytesRef::bytesEquals(const BytesRef& other) const {
    if (length != other.length) return false;
    if (length == 0) return true;
    return std::memcmp(bytes.data() + offset,
                       other.bytes.data() + other.offset,
                       static_cast<std::size_t>(length)) == 0;
}

int BytesRef::compareTo(const BytesRef& other) const {
    int minLen = length < other.length ? length : other.length;
    if (minLen > 0) {
        int cmp = std::memcmp(bytes.data() + offset,
                              other.bytes.data() + other.offset,
                              static_cast<std::size_t>(minLen));
        if (cmp != 0) return cmp;
    }
    return length - other.length;
}

std::size_t BytesRef::hashCode() const {
    // FNV-1 over the slice. Matches Lucene's hashing intent; exact bit-compat
    // with Java's int hashCode is not required (we don't cross the boundary).
    std::size_t h = 0;
    for (int i = 0; i < length; i++) {
        h = (h * 31) + bytes[static_cast<std::size_t>(offset + i)];
    }
    return h;
}

std::string BytesRef::utf8ToString() const {
    return std::string(reinterpret_cast<const char*>(bytes.data() + offset),
                       static_cast<std::size_t>(length));
}

}  // namespace lucene
```

- [ ] **Step 4: Add to `cpp-common/lucene/CMakeLists.txt`**

Append:

```cmake
# BytesRef — byte-slice reference for term bytes and stored-field bytes.
add_library(cpp_common_lucene_bytesref STATIC BytesRef.cpp)
target_include_directories(cpp_common_lucene_bytesref PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bytesref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_bytesref test_bytesref_main.cpp)
target_link_libraries(cpp_common_lucene_test_bytesref PRIVATE cpp_common_lucene_bytesref)
target_compile_options(cpp_common_lucene_test_bytesref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_bytesref COMMAND cpp_common_lucene_test_bytesref)
set_tests_properties(cpp_common_lucene_bytesref PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and test**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_bytesref 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_bytesref --output-on-failure
```

Expected: build clean; test prints `OK`; test passes.

- [ ] **Step 6: Commit**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
git add cpp-common/lucene/BytesRef.hpp cpp-common/lucene/BytesRef.cpp \
        cpp-common/lucene/test_bytesref_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: BytesRef (byte-slice reference)"
```

---

## Task 3: `IntsRef`

**Files:**
- Create: `cpp-common/lucene/IntsRef.hpp`
- Create: `cpp-common/lucene/IntsRef.cpp`
- Create: `cpp-common/lucene/test_intsref_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/IntsRef.java`

Structurally identical to `BytesRef` but for `int32_t`. Cold per PORT_POLICY (not in the hot-method list), but ported because it's used by `PostingsEnum` (Task 8) for doc/freq arrays. Minimal implementation — stub `toString`, full ports of `equals`, `compareTo`, basic ctor.

- [ ] **Step 1: Write failing test**

Create `cpp-common/lucene/test_intsref_main.cpp`:

```cpp
#include "IntsRef.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Default ctor
    {
        lucene::IntsRef r;
        CHECK(r.length == 0);
    }
    // Constructor from vector
    {
        std::vector<int32_t> v = {1, 2, 3, 4};
        lucene::IntsRef r(v);
        CHECK(r.length == 4);
        CHECK(r.ints[0] == 1);
        CHECK(r.ints[3] == 4);
    }
    // intsEquals
    {
        lucene::IntsRef a({1, 2, 3}), b({1, 2, 3}), c({1, 2, 4});
        CHECK(a.intsEquals(b));
        CHECK(!a.intsEquals(c));
    }
    // compareTo (lexicographic)
    {
        lucene::IntsRef a({1, 2, 3}), b({1, 2, 4}), c({1, 2});
        CHECK(a.compareTo(b) < 0);
        CHECK(a.compareTo(c) > 0);  // longer > shorter if prefix matches
    }
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write declarations**

Create `cpp-common/lucene/IntsRef.hpp`:

```cpp
#ifndef CPP_COMMON_LUCENE_INTSREF_HPP
#define CPP_COMMON_LUCENE_INTSREF_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/IntsRef.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <cstdint>
#include <vector>

namespace lucene {

class IntsRef {
public:
    std::vector<int32_t> ints;
    int offset;
    int length;

    IntsRef();
    explicit IntsRef(int capacity);
    IntsRef(const std::vector<int32_t>& v);
    IntsRef(const std::vector<int32_t>& v, int off, int len);
    IntsRef(std::initializer_list<int32_t> list);

    bool intsEquals(const IntsRef& other) const;
    int  compareTo(const IntsRef& other) const;
};

}  // namespace lucene

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-common/lucene/IntsRef.cpp`:

```cpp
#include "IntsRef.hpp"

namespace lucene {

IntsRef::IntsRef() : offset(0), length(0) {}
IntsRef::IntsRef(int capacity) : ints(static_cast<std::size_t>(capacity), 0),
                                 offset(0), length(0) {}
IntsRef::IntsRef(const std::vector<int32_t>& v)
    : ints(v), offset(0), length(static_cast<int>(v.size())) {}
IntsRef::IntsRef(const std::vector<int32_t>& v, int off, int len)
    : ints(v), offset(off), length(len) {}
IntsRef::IntsRef(std::initializer_list<int32_t> list)
    : ints(list), offset(0), length(static_cast<int>(list.size())) {}

bool IntsRef::intsEquals(const IntsRef& other) const {
    if (length != other.length) return false;
    for (int i = 0; i < length; i++) {
        if (ints[static_cast<std::size_t>(offset + i)] !=
            other.ints[static_cast<std::size_t>(other.offset + i)]) return false;
    }
    return true;
}

int IntsRef::compareTo(const IntsRef& other) const {
    int minLen = length < other.length ? length : other.length;
    for (int i = 0; i < minLen; i++) {
        int32_t a = ints[static_cast<std::size_t>(offset + i)];
        int32_t b = other.ints[static_cast<std::size_t>(other.offset + i)];
        if (a != b) return a < b ? -1 : 1;
    }
    return length - other.length;
}

}  // namespace lucene
```

- [ ] **Step 4: Add to CMakeLists**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
# IntsRef — int-slice reference (used by PostingsEnum in Phase α Task 8).
add_library(cpp_common_lucene_intsref STATIC IntsRef.cpp)
target_include_directories(cpp_common_lucene_intsref PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_intsref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_intsref test_intsref_main.cpp)
target_link_libraries(cpp_common_lucene_test_intsref PRIVATE cpp_common_lucene_intsref)
target_compile_options(cpp_common_lucene_test_intsref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_intsref COMMAND cpp_common_lucene_test_intsref)
set_tests_properties(cpp_common_lucene_intsref PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and test**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_intsref 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_intsref --output-on-failure
```

Expected: test passes, prints `OK`.

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/IntsRef.hpp cpp-common/lucene/IntsRef.cpp \
        cpp-common/lucene/test_intsref_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: IntsRef (int-slice reference)"
```

---

## Task 4: `Term`

**Files:**
- Create: `cpp-common/lucene/Term.hpp`
- Create: `cpp-common/lucene/Term.cpp`
- Create: `cpp-common/lucene/test_term_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/Term.java`

`Term` is `(field: String, bytes: BytesRef)`. It identifies a term in a specific field.

**Public interface:**

```cpp
namespace lucene {
class Term {
public:
    std::string field;
    std::shared_ptr<BytesRef> bytes;   // shared_ptr per design brief §7 rule 1

    Term(const std::string& field, std::shared_ptr<BytesRef> bytes);
    Term(const std::string& field, const std::string& text);  // convenience: wraps text in a BytesRef

    bool equals(const Term& other) const;
    int  compareTo(const Term& other) const;  // field first, then bytes
    std::string text() const;                  // bytes.utf8ToString()
};
}
```

- [ ] **Step 1: Write failing test**

Create `cpp-common/lucene/test_term_main.cpp`:

```cpp
#include "Term.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Convenience ctor with text
    {
        lucene::Term t("body", "hello");
        CHECK(t.field == "body");
        CHECK(t.text() == "hello");
        CHECK(t.bytes != nullptr);
    }
    // shared_ptr ctor
    {
        auto br = std::make_shared<lucene::BytesRef>("world");
        lucene::Term t("title", br);
        CHECK(t.field == "title");
        CHECK(t.bytes.get() == br.get());  // shares the same BytesRef
    }
    // equals: same field, same bytes
    {
        lucene::Term a("body", "hello"), b("body", "hello"), c("body", "world"), d("title", "hello");
        CHECK(a.equals(b));
        CHECK(!a.equals(c));
        CHECK(!a.equals(d));
    }
    // compareTo: field first, then bytes
    {
        lucene::Term a("body", "zzz"), b("title", "aaa");
        CHECK(a.compareTo(b) < 0);  // body < title lexicographically
        lucene::Term c("body", "aaa"), d("body", "zzz");
        CHECK(c.compareTo(d) < 0);
    }
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write declarations**

Create `cpp-common/lucene/Term.hpp`:

```cpp
#ifndef CPP_COMMON_LUCENE_TERM_HPP
#define CPP_COMMON_LUCENE_TERM_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/index/Term.java

#include "BytesRef.hpp"
#include <memory>
#include <string>

namespace lucene {

class Term {
public:
    std::string field;
    std::shared_ptr<BytesRef> bytes;

    Term(const std::string& field, std::shared_ptr<BytesRef> bytes);
    Term(const std::string& field, const std::string& text);

    bool equals(const Term& other) const;
    int  compareTo(const Term& other) const;
    std::string text() const;
};

}  // namespace lucene

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-common/lucene/Term.cpp`:

```cpp
#include "Term.hpp"

namespace lucene {

Term::Term(const std::string& f, std::shared_ptr<BytesRef> b)
    : field(f), bytes(std::move(b)) {}

Term::Term(const std::string& f, const std::string& text)
    : field(f), bytes(std::make_shared<BytesRef>(text)) {}

bool Term::equals(const Term& other) const {
    if (field != other.field) return false;
    if (!bytes || !other.bytes) return bytes == other.bytes;
    return bytes->bytesEquals(*other.bytes);
}

int Term::compareTo(const Term& other) const {
    int f = field.compare(other.field);
    if (f != 0) return f < 0 ? -1 : 1;
    return bytes->compareTo(*other.bytes);
}

std::string Term::text() const {
    return bytes ? bytes->utf8ToString() : std::string();
}

}  // namespace lucene
```

- [ ] **Step 4: Add to CMakeLists**

Append:

```cmake
# Term — (field, BytesRef) pair identifying a term.
add_library(cpp_common_lucene_term STATIC Term.cpp)
target_include_directories(cpp_common_lucene_term PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_term PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_term PUBLIC cpp_common_lucene_bytesref)

add_executable(cpp_common_lucene_test_term test_term_main.cpp)
target_link_libraries(cpp_common_lucene_test_term PRIVATE cpp_common_lucene_term)
target_compile_options(cpp_common_lucene_test_term PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_term COMMAND cpp_common_lucene_test_term)
set_tests_properties(cpp_common_lucene_term PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Build and test**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_term 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_term --output-on-failure
```

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/Term.hpp cpp-common/lucene/Term.cpp \
        cpp-common/lucene/test_term_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: Term (field, BytesRef) pair"
```

---

## Task 5: `PriorityQueue<T>` (header-only templated min-heap)

**Files:**
- Create: `cpp-common/lucene/PriorityQueue.hpp`
- Create: `cpp-common/lucene/test_priority_queue_main.cpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/util/PriorityQueue.java`

PriorityQueue is HOT: `downHeap` has 34 samples in the execution profile. Templated min-heap; `HitQueue` (Phase δ) extends it to get top-N scoring. Must implement `downHeap`, `upHeap`, `insertWithOverflow`, `top`, `pop`, `size`.

Lucene's PriorityQueue uses abstract `lessThan(T a, T b)` that subclasses override. In C++, we make it a virtual template method — so the derived class provides the comparison.

**Design choice:** Lucene uses a 1-indexed array with `heap[1]` as root. Preserve that convention (simpler port).

**Public interface:**

```cpp
namespace lucene {
template <typename T>
class PriorityQueue {
public:
    explicit PriorityQueue(int maxSize);
    virtual ~PriorityQueue() = default;

    int size() const;
    T top() const;                           // returns default T if empty
    T pop();                                 // returns default T if empty; removes top
    T add(const T& element);                 // inserts; throws if full (shouldn't happen in Lucene usage)
    T insertWithOverflow(const T& element);  // inserts, returns evicted element
    void clear();

protected:
    virtual bool lessThan(const T& a, const T& b) const = 0;
    // Exposed for tests; Lucene exposes as package-private.
    std::vector<T> heap_;  // 1-indexed; heap_[0] unused
    int size_;
    int maxSize_;

    void downHeap(int i);
    void upHeap(int i);
};
}
```

Because the template must be compile-time, implementation lives in the `.hpp`.

- [ ] **Step 1: Write failing test**

Create `cpp-common/lucene/test_priority_queue_main.cpp`:

```cpp
#include "PriorityQueue.hpp"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

// Concrete IntMinQueue: lowest int floats to top.
class IntMinQueue : public lucene::PriorityQueue<int> {
public:
    explicit IntMinQueue(int maxSize) : lucene::PriorityQueue<int>(maxSize) {}
protected:
    bool lessThan(const int& a, const int& b) const override { return a < b; }
};

int main() {
    IntMinQueue q(5);
    CHECK(q.size() == 0);

    // add under capacity
    q.add(3);
    q.add(1);
    q.add(4);
    q.add(1);
    q.add(5);
    CHECK(q.size() == 5);
    CHECK(q.top() == 1);  // smallest

    // pop drains in ascending order
    CHECK(q.pop() == 1);
    CHECK(q.pop() == 1);
    CHECK(q.pop() == 3);
    CHECK(q.pop() == 4);
    CHECK(q.pop() == 5);
    CHECK(q.size() == 0);

    // insertWithOverflow: when full, evict the smallest (because we're min-heap on "lessThan=a<b",
    // so the TOP is the smallest — insertWithOverflow replaces the top with the new element
    // if the new element is larger, returning the evicted smaller element).
    IntMinQueue q2(3);
    q2.add(5);
    q2.add(3);
    q2.add(7);  // heap now has {3, 5, 7}; top is 3
    int evicted = q2.insertWithOverflow(4);
    CHECK(evicted == 3);  // 4 > 3, so 3 is evicted and 4 takes its place
    CHECK(q2.size() == 3);
    CHECK(q2.top() == 4);

    evicted = q2.insertWithOverflow(2);
    CHECK(evicted == 2);  // 2 is not > top(4), so 2 itself is evicted
    CHECK(q2.top() == 4);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write header-only implementation**

Create `cpp-common/lucene/PriorityQueue.hpp`:

```cpp
#ifndef CPP_COMMON_LUCENE_PRIORITY_QUEUE_HPP
#define CPP_COMMON_LUCENE_PRIORITY_QUEUE_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/PriorityQueue.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <vector>

namespace lucene {

template <typename T>
class PriorityQueue {
public:
    explicit PriorityQueue(int maxSize)
        : heap_(static_cast<std::size_t>(maxSize) + 1, T{}),
          size_(0), maxSize_(maxSize) {}
    virtual ~PriorityQueue() = default;

    int size() const { return size_; }

    T top() const {
        return size_ > 0 ? heap_[1] : T{};
    }

    T pop() {
        if (size_ == 0) return T{};
        T result = heap_[1];
        heap_[1] = heap_[static_cast<std::size_t>(size_)];
        heap_[static_cast<std::size_t>(size_)] = T{};
        size_--;
        downHeap(1);
        return result;
    }

    T add(const T& element) {
        size_++;
        heap_[static_cast<std::size_t>(size_)] = element;
        upHeap(size_);
        return heap_[1];
    }

    T insertWithOverflow(const T& element) {
        if (size_ < maxSize_) {
            add(element);
            return T{};
        }
        // Full — if new element "beats" current top (i.e. top.lessThan(element)),
        // replace top. Otherwise return element itself as evicted.
        if (size_ > 0 && lessThan(heap_[1], element)) {
            T evicted = heap_[1];
            heap_[1] = element;
            downHeap(1);
            return evicted;
        }
        return element;
    }

    void clear() {
        for (std::size_t i = 0; i <= static_cast<std::size_t>(size_); i++) {
            heap_[i] = T{};
        }
        size_ = 0;
    }

protected:
    virtual bool lessThan(const T& a, const T& b) const = 0;

    std::vector<T> heap_;
    int size_;
    int maxSize_;

    void downHeap(int i) {
        T node = heap_[static_cast<std::size_t>(i)];
        int j = i * 2;
        int k = j + 1;
        if (k <= size_ && lessThan(heap_[static_cast<std::size_t>(k)],
                                   heap_[static_cast<std::size_t>(j)])) {
            j = k;
        }
        while (j <= size_ && lessThan(heap_[static_cast<std::size_t>(j)], node)) {
            heap_[static_cast<std::size_t>(i)] = heap_[static_cast<std::size_t>(j)];
            i = j;
            j = i * 2;
            k = j + 1;
            if (k <= size_ && lessThan(heap_[static_cast<std::size_t>(k)],
                                       heap_[static_cast<std::size_t>(j)])) {
                j = k;
            }
        }
        heap_[static_cast<std::size_t>(i)] = node;
    }

    void upHeap(int i) {
        T node = heap_[static_cast<std::size_t>(i)];
        int j = i >> 1;
        while (j > 0 && lessThan(node, heap_[static_cast<std::size_t>(j)])) {
            heap_[static_cast<std::size_t>(i)] = heap_[static_cast<std::size_t>(j)];
            i = j;
            j = j >> 1;
        }
        heap_[static_cast<std::size_t>(i)] = node;
    }
};

}  // namespace lucene

#endif
```

- [ ] **Step 3: Add test target to CMakeLists**

Append:

```cmake
# PriorityQueue is header-only (template) — test target only.
add_executable(cpp_common_lucene_test_priority_queue test_priority_queue_main.cpp)
target_include_directories(cpp_common_lucene_test_priority_queue PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_priority_queue PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_priority_queue COMMAND cpp_common_lucene_test_priority_queue)
set_tests_properties(cpp_common_lucene_priority_queue PROPERTIES LABELS "unit")
```

- [ ] **Step 4: Build and test**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_common_lucene_test_priority_queue 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R cpp_common_lucene_priority_queue --output-on-failure
```

Expected: test passes, prints `OK`. If the min-heap semantics don't match (insertWithOverflow returns wrong value), re-read the Java source's `lessThan` semantics carefully: Lucene defines "top" as the element where `lessThan(top, other) == true` for all others — i.e. the smallest under the subclass's `lessThan`. The min-heap test above assumes exactly that.

- [ ] **Step 5: Commit**

```bash
git add cpp-common/lucene/PriorityQueue.hpp \
        cpp-common/lucene/test_priority_queue_main.cpp cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: PriorityQueue<T> templated min-heap"
```

---

## Task 6: `SimplifiedInvIndex` — binary reader

**Files:**
- Create: `cpp-lusearch/SimplifiedInvIndex.hpp`
- Create: `cpp-lusearch/SimplifiedInvIndex.cpp`
- Create: `cpp-lusearch/test_simplified_invindex_main.cpp`
- Modify: `cpp-lusearch/CMakeLists.txt`

**Java source:** Not Lucene — this is the L3 boundary class that **replaces** Lucene's codec layer. Algorithm source is `c-lusearch/index_reader.c`.

**Reader contract per `cpp-lusearch/INDEX_FORMAT.md`:**

1. Open `<dir>/index.bin`, read `u32 num_terms`, `u32 num_docs`.
2. For each term: read `u16 term_length`, `byte[]` term bytes, `u32 doc_count`, `doc_count` × `(u32 doc_id, u32 term_freq)` postings.
3. Open optional `<dir>/norms.bin`, read `u32 num_docs` (must match), `byte[num_docs]` SmallFloat-encoded norms.
4. Compute `sum_total_term_freq` and `avg_doc_length`.

**Public interface (Phase α — terms + postings only; stored fields deferred):**

```cpp
namespace cpplusearch {

// One posting in a term's posting list.
struct Posting {
    uint32_t docId;
    uint32_t termFreq;
};

// One term's entry: the term bytes + its sorted posting list.
struct TermEntry {
    std::shared_ptr<lucene::BytesRef> term;
    std::vector<Posting> postings;
};

class SimplifiedInvIndex {
public:
    // Loads index.bin + (optional) norms.bin from the given directory.
    // Throws std::runtime_error on open/read failure.
    static std::shared_ptr<SimplifiedInvIndex> load(const std::string& dir);

    int numTerms() const;
    int numDocs() const;
    int64_t sumTotalTermFreq() const;
    float avgDocLength() const;

    // Binary search on sorted terms. Returns nullptr if not found.
    const TermEntry* lookup(const lucene::BytesRef& term) const;

    // Norms access (nullptr if norms.bin was absent).
    const std::vector<uint8_t>* norms() const;

    // For iteration (Task 7's Terms class wraps these).
    const std::vector<TermEntry>& allTerms() const;

private:
    SimplifiedInvIndex() = default;
    std::vector<TermEntry> terms_;  // sorted by term.bytes lexicographically
    int numDocs_ = 0;
    int64_t sumTotalTermFreq_ = 0;
    float avgDocLength_ = 0.0f;
    std::shared_ptr<std::vector<uint8_t>> norms_;  // nullptr if norms.bin absent
};

}  // namespace cpplusearch
```

- [ ] **Step 1: Write the failing test using c-luindex's small index**

The test requires c-luindex's small index at `c-luindex/index/`. Build it first if missing.

Create `cpp-lusearch/test_simplified_invindex_main.cpp`:

```cpp
#include "SimplifiedInvIndex.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Path to c-luindex's small index. Test skips if not present; caller builds
    // the index via `cd c-luindex && ./luindex -s small`.
    std::string index_dir = "../../c-luindex/index";
    if (!std::filesystem::exists(index_dir + "/index.bin")) {
        std::fprintf(stderr,
            "SKIP: c-luindex small index not found at %s/index.bin\n"
            "  Build it: (cd c-luindex && ./luindex -s small)\n", index_dir.c_str());
        return 0;  // pass as skip
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(index_dir);
    CHECK(idx != nullptr);
    CHECK(idx->numTerms() > 0);
    CHECK(idx->numDocs() > 0);
    CHECK(idx->sumTotalTermFreq() > 0);
    CHECK(idx->avgDocLength() > 0.0f);

    std::fprintf(stderr, "Loaded index: %d terms, %d docs, avgDocLength=%.2f\n",
                 idx->numTerms(), idx->numDocs(), idx->avgDocLength());

    // Lookup a term that should exist (DaCapo small Wikipedia sample — "anarchism" is in "anarchism")
    lucene::BytesRef search_term("anarchism");
    const cpplusearch::TermEntry* entry = idx->lookup(search_term);
    if (entry) {
        std::fprintf(stderr, "Found 'anarchism': %zu postings\n", entry->postings.size());
        CHECK(entry->postings.size() > 0);
    } else {
        std::fprintf(stderr, "'anarchism' not found (OK if corpus differs)\n");
    }

    // Lookup a term that should not exist
    lucene::BytesRef missing("zzzzzzzzz_not_a_real_term_qqq");
    CHECK(idx->lookup(missing) == nullptr);

    // Norms (may be absent)
    const auto* n = idx->norms();
    if (n) {
        CHECK(n->size() == static_cast<std::size_t>(idx->numDocs()));
        std::fprintf(stderr, "norms: %zu bytes\n", n->size());
    }

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write the declarations**

Create `cpp-lusearch/SimplifiedInvIndex.hpp`:

```cpp
#ifndef CPP_LUSEARCH_SIMPLIFIED_INVINDEX_HPP
#define CPP_LUSEARCH_SIMPLIFIED_INVINDEX_HPP

// L3 below-codec boundary: reads c-luindex's binary format per
// cpp-lusearch/INDEX_FORMAT.md. Algorithm transliterated from
// benchmarks/c-lusearch/index_reader.c.

#include "BytesRef.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cpplusearch {

struct Posting {
    uint32_t docId;
    uint32_t termFreq;
};

struct TermEntry {
    std::shared_ptr<lucene::BytesRef> term;
    std::vector<Posting> postings;
};

class SimplifiedInvIndex {
public:
    static std::shared_ptr<SimplifiedInvIndex> load(const std::string& dir);

    int numTerms() const;
    int numDocs() const;
    int64_t sumTotalTermFreq() const;
    float avgDocLength() const;

    const TermEntry* lookup(const lucene::BytesRef& term) const;
    const std::vector<uint8_t>* norms() const;
    const std::vector<TermEntry>& allTerms() const;

private:
    SimplifiedInvIndex() = default;
    std::vector<TermEntry> terms_;
    int numDocs_ = 0;
    int64_t sumTotalTermFreq_ = 0;
    float avgDocLength_ = 0.0f;
    std::shared_ptr<std::vector<uint8_t>> norms_;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-lusearch/SimplifiedInvIndex.cpp`:

```cpp
#include "SimplifiedInvIndex.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace cpplusearch {

namespace {

template <typename T>
T read_scalar(std::ifstream& f, const std::string& path) {
    T v;
    f.read(reinterpret_cast<char*>(&v), sizeof(T));
    if (!f) throw std::runtime_error("short read at " + path);
    return v;
}

}  // namespace

std::shared_ptr<SimplifiedInvIndex>
SimplifiedInvIndex::load(const std::string& dir) {
    auto idx = std::shared_ptr<SimplifiedInvIndex>(new SimplifiedInvIndex());

    const std::string ipath = dir + "/index.bin";
    std::ifstream f(ipath, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + ipath);

    uint32_t num_terms = read_scalar<uint32_t>(f, ipath);
    idx->numDocs_      = static_cast<int>(read_scalar<uint32_t>(f, ipath));

    idx->terms_.reserve(num_terms);
    for (uint32_t i = 0; i < num_terms; i++) {
        uint16_t tlen = read_scalar<uint16_t>(f, ipath);
        std::vector<uint8_t> tbytes(tlen);
        if (tlen > 0) {
            f.read(reinterpret_cast<char*>(tbytes.data()), tlen);
            if (!f) throw std::runtime_error("short read (term bytes) in " + ipath);
        }
        uint32_t doc_count = read_scalar<uint32_t>(f, ipath);

        TermEntry entry;
        entry.term = std::make_shared<lucene::BytesRef>(tbytes);
        entry.postings.resize(doc_count);
        for (uint32_t j = 0; j < doc_count; j++) {
            entry.postings[j].docId    = read_scalar<uint32_t>(f, ipath);
            entry.postings[j].termFreq = read_scalar<uint32_t>(f, ipath);
        }
        idx->terms_.push_back(std::move(entry));
    }
    f.close();

    // Derived
    int64_t sum = 0;
    for (const auto& te : idx->terms_) {
        for (const auto& p : te.postings) {
            sum += p.termFreq;
        }
    }
    idx->sumTotalTermFreq_ = sum;
    idx->avgDocLength_ = idx->numDocs_ > 0
        ? static_cast<float>(static_cast<double>(sum) / static_cast<double>(idx->numDocs_))
        : 0.0f;

    // Optional norms.bin
    const std::string npath = dir + "/norms.bin";
    std::ifstream nf(npath, std::ios::binary);
    if (nf) {
        uint32_t n_docs = read_scalar<uint32_t>(nf, npath);
        if (static_cast<int>(n_docs) != idx->numDocs_) {
            throw std::runtime_error("norms.bin num_docs mismatch in " + npath);
        }
        auto buf = std::make_shared<std::vector<uint8_t>>(n_docs);
        nf.read(reinterpret_cast<char*>(buf->data()), n_docs);
        if (!nf) throw std::runtime_error("short read (norms) in " + npath);
        idx->norms_ = std::move(buf);
    }

    return idx;
}

int SimplifiedInvIndex::numTerms() const { return static_cast<int>(terms_.size()); }
int SimplifiedInvIndex::numDocs() const { return numDocs_; }
int64_t SimplifiedInvIndex::sumTotalTermFreq() const { return sumTotalTermFreq_; }
float SimplifiedInvIndex::avgDocLength() const { return avgDocLength_; }

const TermEntry* SimplifiedInvIndex::lookup(const lucene::BytesRef& term) const {
    // Binary search — terms are lexicographically sorted per INDEX_FORMAT.md.
    int lo = 0, hi = static_cast<int>(terms_.size()) - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = terms_[static_cast<std::size_t>(mid)].term->compareTo(term);
        if (cmp == 0) return &terms_[static_cast<std::size_t>(mid)];
        if (cmp < 0)  lo = mid + 1;
        else          hi = mid - 1;
    }
    return nullptr;
}

const std::vector<uint8_t>* SimplifiedInvIndex::norms() const {
    return norms_ ? norms_.get() : nullptr;
}

const std::vector<TermEntry>& SimplifiedInvIndex::allTerms() const {
    return terms_;
}

}  // namespace cpplusearch
```

- [ ] **Step 4: Add targets to `cpp-lusearch/CMakeLists.txt`**

Append to `cpp-lusearch/CMakeLists.txt`:

```cmake
# SimplifiedInvIndex — L3 below-codec reader. Reads c-luindex's binary format.
add_library(cpp_lusearch_invindex STATIC SimplifiedInvIndex.cpp)
target_include_directories(cpp_lusearch_invindex PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_invindex PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_invindex PUBLIC cpp_common_lucene_bytesref)

add_executable(cpp_lusearch_test_simplified_invindex test_simplified_invindex_main.cpp)
target_link_libraries(cpp_lusearch_test_simplified_invindex PRIVATE cpp_lusearch_invindex)
target_compile_options(cpp_lusearch_test_simplified_invindex PRIVATE ${CPP_LUSEARCH_WARNINGS})
# Note: test relies on c-luindex's small index at c-luindex/index/. It skips
# gracefully if absent, so no data dependency in CMake.
set_target_properties(cpp_lusearch_test_simplified_invindex PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME cpp_lusearch_simplified_invindex
         COMMAND cpp_lusearch_test_simplified_invindex
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_simplified_invindex PROPERTIES LABELS "unit")
```

- [ ] **Step 5: Ensure c-luindex small index exists, then build + test**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
# Build c-luindex only if not already built (avoids tokenizer.c break: try, ignore fail)
if [ ! -f c-luindex/luindex ]; then
  (cd c-luindex && make 2>&1 | tail -5) || true
fi
# If luindex still doesn't exist OR the small index is missing, the cpp test will skip gracefully.
if [ ! -f c-luindex/index/index.bin ] && [ -x c-luindex/luindex ]; then
  (cd c-luindex && ./luindex -s small 2>&1 | tail -5) || true
fi
ls -la c-luindex/index/*.bin 2>&1 | head -3

cmake --build build -j --target cpp_lusearch_test_simplified_invindex 2>&1 | tail -5
ctest --test-dir build -R cpp_lusearch_simplified_invindex --output-on-failure
```

Expected: test passes, either runs the real index and prints "Loaded index: N terms, M docs" OR prints "SKIP: c-luindex small index not found" and returns 0. Either is PASS.

If c-luindex builds at least `index_reader.o` + `luindex.o` cleanly (the broken file is `tokenizer.c` — which luindex needs, so luindex itself won't build), the fallback is: find any c-luindex index.bin on the machine. If none exists, write a tiny Python or C helper that synthesizes a fake `index.bin` + `norms.bin` using the format spec, so the unit test can run. That helper lives under `cpp-lusearch/test_fixtures/` — commit it if created.

Pragmatic alternative if c-luindex can't build: port just enough of c-luindex's writer (a ~50-line helper in `cpp-lusearch/test_fixtures/make_tiny_index.c` that writes a hardcoded 5-term / 10-doc index) to produce a test fixture. Then the test uses that fixture. This removes the runtime dependency on c-luindex being buildable.

- [ ] **Step 6: Commit**

```bash
git add cpp-lusearch/SimplifiedInvIndex.hpp cpp-lusearch/SimplifiedInvIndex.cpp \
        cpp-lusearch/test_simplified_invindex_main.cpp cpp-lusearch/CMakeLists.txt
# And any test_fixtures/ if created:
git add cpp-lusearch/test_fixtures/ 2>/dev/null || true
git commit -m "cpp-lusearch: SimplifiedInvIndex (L3 below-codec reader)"
```

---

## Task 7: `Terms` abstract + `SimplifiedInvIndexTerms` concrete

**Files:**
- Create: `cpp-lusearch/Terms.hpp`
- Create: `cpp-lusearch/Terms.cpp`
- Create: `cpp-lusearch/test_terms_main.cpp`
- Modify: `cpp-lusearch/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/Terms.java` (abstract) and `TermsEnum.java`.

Lucene's `Terms` is a per-field term dictionary accessor. It has an `iterator()` that returns a `TermsEnum` (cursor over terms), plus metadata like `size()`, `getSumTotalTermFreq()`, `getDocCount()`.

For Phase α we keep it simple: `Terms` is abstract with a `seek(BytesRef) -> PostingsEnum*` method. That's narrower than Java's full `TermsEnum` cursor, but it's all cpp-lusearch's search path needs — the hot query pattern is "look up a term, walk its postings" not "iterate over terms lexicographically."

**Public interface:**

```cpp
namespace cpplusearch {

class PostingsEnum;  // forward (defined in Task 8)

class Terms {
public:
    virtual ~Terms() = default;

    // Total number of terms in this field.
    virtual int64_t size() const = 0;
    // Number of docs that have at least one term in this field.
    virtual int64_t getDocCount() const = 0;
    // Sum of term_freq across all terms.
    virtual int64_t getSumTotalTermFreq() const = 0;

    // Look up a term; returns a PostingsEnum for its postings, or nullptr if not found.
    virtual std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const = 0;
};

// Concrete: backed by SimplifiedInvIndex. Used by cpp-lusearch's IndexReader (Phase β).
class SimplifiedInvIndexTerms : public Terms {
public:
    explicit SimplifiedInvIndexTerms(std::shared_ptr<SimplifiedInvIndex> idx);

    int64_t size() const override;
    int64_t getDocCount() const override;
    int64_t getSumTotalTermFreq() const override;
    std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const override;

private:
    std::shared_ptr<SimplifiedInvIndex> idx_;
};

}  // namespace cpplusearch
```

- [ ] **Step 1: Write failing test**

Create `cpp-lusearch/test_terms_main.cpp`:

```cpp
#include "Terms.hpp"
#include "SimplifiedInvIndex.hpp"
#include "PostingsEnum.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <filesystem>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    std::string index_dir = "../../c-luindex/index";
    if (!std::filesystem::exists(index_dir + "/index.bin")) {
        std::fprintf(stderr, "SKIP: c-luindex small index not found\n");
        return 0;
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(index_dir);
    auto terms = std::make_shared<cpplusearch::SimplifiedInvIndexTerms>(idx);

    CHECK(terms->size() == idx->numTerms());
    CHECK(terms->getSumTotalTermFreq() == idx->sumTotalTermFreq());

    // Virtual dispatch check — Terms is abstract; make sure we're calling through the vtable.
    std::shared_ptr<cpplusearch::Terms> base = terms;
    CHECK(base->size() == idx->numTerms());

    // Lookup an existing term (corpus-dependent; "anarchism" is a safe bet in DaCapo's Wikipedia sample)
    lucene::BytesRef search("anarchism");
    auto pe = base->postings(search);
    if (pe) {
        std::fprintf(stderr, "Terms::postings returned a PostingsEnum for 'anarchism'\n");
    }

    // Non-existent term: returns nullptr
    lucene::BytesRef missing("zzzzzz_not_real_term_xyz");
    auto pe2 = base->postings(missing);
    CHECK(pe2 == nullptr);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
```

- [ ] **Step 2: Write declarations**

Create `cpp-lusearch/Terms.hpp`:

```cpp
#ifndef CPP_LUSEARCH_TERMS_HPP
#define CPP_LUSEARCH_TERMS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.Terms (abstract)
// narrowed to what the cpp-lusearch search path needs: per-term postings lookup.

#include "BytesRef.hpp"
#include "SimplifiedInvIndex.hpp"
#include <cstdint>
#include <memory>

namespace cpplusearch {

class PostingsEnum;  // forward

class Terms {
public:
    virtual ~Terms() = default;
    virtual int64_t size() const = 0;
    virtual int64_t getDocCount() const = 0;
    virtual int64_t getSumTotalTermFreq() const = 0;
    virtual std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const = 0;
};

class SimplifiedInvIndexTerms : public Terms {
public:
    explicit SimplifiedInvIndexTerms(std::shared_ptr<SimplifiedInvIndex> idx);
    int64_t size() const override;
    int64_t getDocCount() const override;
    int64_t getSumTotalTermFreq() const override;
    std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const override;

private:
    std::shared_ptr<SimplifiedInvIndex> idx_;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 3: Implement**

Create `cpp-lusearch/Terms.cpp`. Note: the implementation of `postings()` depends on `PostingsEnum` (Task 8). Until Task 8 lands, the method returns `nullptr` as a stub; Task 8's final step updates this file.

```cpp
#include "Terms.hpp"

namespace cpplusearch {

SimplifiedInvIndexTerms::SimplifiedInvIndexTerms(std::shared_ptr<SimplifiedInvIndex> idx)
    : idx_(std::move(idx)) {}

int64_t SimplifiedInvIndexTerms::size() const {
    return idx_->numTerms();
}

int64_t SimplifiedInvIndexTerms::getDocCount() const {
    // All terms cover the same document set in c-luindex's simplified format
    // (we don't track per-term doc coverage separately). Return numDocs as
    // a conservative approximation. Phase β's CollectionStatistics will use
    // this; BM25 treats it as an upper bound for IDF.
    return idx_->numDocs();
}

int64_t SimplifiedInvIndexTerms::getSumTotalTermFreq() const {
    return idx_->sumTotalTermFreq();
}

std::shared_ptr<PostingsEnum>
SimplifiedInvIndexTerms::postings(const lucene::BytesRef& term) const {
    // Stub — Task 8's final step replaces this body with:
    //   const TermEntry* entry = idx_->lookup(term);
    //   return entry ? std::make_shared<SimplifiedInvIndexPostingsEnum>(entry) : nullptr;
    (void)term;
    return nullptr;
}

}  // namespace cpplusearch
```

- [ ] **Step 4: Add to CMakeLists.txt**

Append to `cpp-lusearch/CMakeLists.txt`:

```cmake
# Terms abstract + concrete backed by SimplifiedInvIndex.
add_library(cpp_lusearch_terms STATIC Terms.cpp)
target_include_directories(cpp_lusearch_terms PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_terms PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_terms PUBLIC cpp_lusearch_invindex)

add_executable(cpp_lusearch_test_terms test_terms_main.cpp)
target_link_libraries(cpp_lusearch_test_terms PRIVATE cpp_lusearch_terms)
target_compile_options(cpp_lusearch_test_terms PRIVATE ${CPP_LUSEARCH_WARNINGS})
set_target_properties(cpp_lusearch_test_terms PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME cpp_lusearch_terms
         COMMAND cpp_lusearch_test_terms
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_terms PROPERTIES LABELS "unit")
```

The test binary will not link until Task 8 adds `PostingsEnum.cpp` — that's expected. Build in Step 5 verifies this; the test becomes fully passing only after Task 8's final step.

- [ ] **Step 5: Verify the library builds (test binary may not link yet)**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_lusearch_terms 2>&1 | tail -5
```

Expected: `cpp_lusearch_terms` library built. If the test exec fails to link because `PostingsEnum` is forward-declared-only and the test `#include "PostingsEnum.hpp"` doesn't resolve, that's OK — test will be reachable after Task 8. Don't try to build `cpp_lusearch_test_terms` yet.

- [ ] **Step 6: Commit**

```bash
git add cpp-lusearch/Terms.hpp cpp-lusearch/Terms.cpp \
        cpp-lusearch/test_terms_main.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: Terms abstract + SimplifiedInvIndexTerms concrete (postings() stubbed)"
```

---

## Task 8: `PostingsEnum` abstract + `SimplifiedInvIndexPostingsEnum` concrete + wire Terms::postings

**Files:**
- Create: `cpp-lusearch/PostingsEnum.hpp`
- Create: `cpp-lusearch/PostingsEnum.cpp`
- Create: `cpp-lusearch/test_postings_enum_main.cpp`
- Modify: `cpp-lusearch/Terms.cpp` (replace the `postings()` stub)
- Modify: `cpp-lusearch/CMakeLists.txt`

**Java source:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/index/PostingsEnum.java` + `DocIdSetIterator.java`.

`PostingsEnum` extends `DocIdSetIterator`; it's a cursor over `(docId, termFreq)` pairs. The hot methods are `nextDoc()` and `freq()`. `PostingsEnum.NO_MORE_DOCS` is the sentinel (`std::numeric_limits<int>::max()` per Lucene's `DocIdSetIterator.NO_MORE_DOCS = Integer.MAX_VALUE`).

**Public interface:**

```cpp
namespace cpplusearch {

class PostingsEnum {
public:
    static constexpr int NO_MORE_DOCS = 0x7FFFFFFF;  // Integer.MAX_VALUE

    virtual ~PostingsEnum() = default;

    // Returns current doc id, or NO_MORE_DOCS if exhausted, or -1 before first nextDoc.
    virtual int docId() const = 0;
    // Advance to next doc. Returns new docId, or NO_MORE_DOCS when exhausted.
    virtual int nextDoc() = 0;
    // Term frequency in the current doc. Undefined before first nextDoc or after NO_MORE_DOCS.
    virtual int freq() const = 0;
    // Total number of docs this enum will yield.
    virtual int64_t cost() const = 0;
};

class SimplifiedInvIndexPostingsEnum : public PostingsEnum {
public:
    explicit SimplifiedInvIndexPostingsEnum(const TermEntry* entry);

    int docId() const override;
    int nextDoc() override;
    int freq() const override;
    int64_t cost() const override;

private:
    const TermEntry* entry_;
    int pos_ = -1;   // index into entry_->postings; -1 means "before first"
    int curDocId_ = -1;
    int curFreq_ = 0;
};

}
```

- [ ] **Step 1: Write failing test**

Create `cpp-lusearch/test_postings_enum_main.cpp`:

```cpp
#include "PostingsEnum.hpp"
#include "SimplifiedInvIndex.hpp"
#include "Terms.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <filesystem>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    std::string index_dir = "../../c-luindex/index";
    if (!std::filesystem::exists(index_dir + "/index.bin")) {
        std::fprintf(stderr, "SKIP: c-luindex small index not found\n");
        return 0;
    }

    auto idx = cpplusearch::SimplifiedInvIndex::load(index_dir);
    auto terms = std::make_shared<cpplusearch::SimplifiedInvIndexTerms>(idx);

    // Find any term with at least 2 postings for a meaningful walk
    const cpplusearch::TermEntry* walkable = nullptr;
    for (const auto& te : idx->allTerms()) {
        if (te.postings.size() >= 2) { walkable = &te; break; }
    }
    if (!walkable) {
        std::fprintf(stderr, "SKIP: no term with >= 2 postings in this index\n");
        return 0;
    }

    // Direct construction
    auto pe = std::make_shared<cpplusearch::SimplifiedInvIndexPostingsEnum>(walkable);
    CHECK(pe->docId() == -1);   // before first nextDoc
    CHECK(pe->cost() == static_cast<int64_t>(walkable->postings.size()));

    int count = 0;
    int prev = -1;
    while (true) {
        int d = pe->nextDoc();
        if (d == cpplusearch::PostingsEnum::NO_MORE_DOCS) break;
        CHECK(d > prev);               // doc ids are monotonically increasing
        CHECK(pe->freq() > 0);         // term freq must be positive
        prev = d;
        count++;
    }
    CHECK(count == static_cast<int>(walkable->postings.size()));

    // Terms::postings() now returns non-null
    lucene::BytesRef term_query(*walkable->term);
    std::shared_ptr<cpplusearch::Terms> base = terms;
    auto pe2 = base->postings(term_query);
    CHECK(pe2 != nullptr);
    CHECK(pe2->docId() == -1);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK (walked %d postings)\n", count);
    return 0;
}
```

- [ ] **Step 2: Write `PostingsEnum.hpp`**

Create `cpp-lusearch/PostingsEnum.hpp`:

```cpp
#ifndef CPP_LUSEARCH_POSTINGS_ENUM_HPP
#define CPP_LUSEARCH_POSTINGS_ENUM_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.PostingsEnum
// (extends DocIdSetIterator). Hot methods: nextDoc, freq.

#include "SimplifiedInvIndex.hpp"
#include <cstdint>

namespace cpplusearch {

class PostingsEnum {
public:
    static constexpr int NO_MORE_DOCS = 0x7FFFFFFF;

    virtual ~PostingsEnum() = default;
    virtual int docId() const = 0;
    virtual int nextDoc() = 0;
    virtual int freq() const = 0;
    virtual int64_t cost() const = 0;
};

class SimplifiedInvIndexPostingsEnum : public PostingsEnum {
public:
    explicit SimplifiedInvIndexPostingsEnum(const TermEntry* entry);
    int docId() const override;
    int nextDoc() override;
    int freq() const override;
    int64_t cost() const override;

private:
    const TermEntry* entry_;
    int pos_ = -1;
    int curDocId_ = -1;
    int curFreq_ = 0;
};

}  // namespace cpplusearch

#endif
```

- [ ] **Step 3: Write `PostingsEnum.cpp`**

Create `cpp-lusearch/PostingsEnum.cpp`:

```cpp
#include "PostingsEnum.hpp"

namespace cpplusearch {

SimplifiedInvIndexPostingsEnum::SimplifiedInvIndexPostingsEnum(const TermEntry* entry)
    : entry_(entry) {}

int SimplifiedInvIndexPostingsEnum::docId() const {
    return curDocId_;
}

int SimplifiedInvIndexPostingsEnum::nextDoc() {
    pos_++;
    if (pos_ >= static_cast<int>(entry_->postings.size())) {
        curDocId_ = NO_MORE_DOCS;
        curFreq_ = 0;
        return NO_MORE_DOCS;
    }
    curDocId_ = static_cast<int>(entry_->postings[static_cast<std::size_t>(pos_)].docId);
    curFreq_  = static_cast<int>(entry_->postings[static_cast<std::size_t>(pos_)].termFreq);
    return curDocId_;
}

int SimplifiedInvIndexPostingsEnum::freq() const {
    return curFreq_;
}

int64_t SimplifiedInvIndexPostingsEnum::cost() const {
    return static_cast<int64_t>(entry_->postings.size());
}

}  // namespace cpplusearch
```

- [ ] **Step 4: Wire `Terms::postings()` now that `PostingsEnum` exists**

Edit `cpp-lusearch/Terms.cpp`. Add `#include "PostingsEnum.hpp"` at the top and replace the stubbed `postings()` body:

```cpp
#include "Terms.hpp"
#include "PostingsEnum.hpp"

namespace cpplusearch {

SimplifiedInvIndexTerms::SimplifiedInvIndexTerms(std::shared_ptr<SimplifiedInvIndex> idx)
    : idx_(std::move(idx)) {}

int64_t SimplifiedInvIndexTerms::size() const { return idx_->numTerms(); }
int64_t SimplifiedInvIndexTerms::getDocCount() const { return idx_->numDocs(); }
int64_t SimplifiedInvIndexTerms::getSumTotalTermFreq() const { return idx_->sumTotalTermFreq(); }

std::shared_ptr<PostingsEnum>
SimplifiedInvIndexTerms::postings(const lucene::BytesRef& term) const {
    const TermEntry* entry = idx_->lookup(term);
    if (!entry) return nullptr;
    return std::make_shared<SimplifiedInvIndexPostingsEnum>(entry);
}

}  // namespace cpplusearch
```

- [ ] **Step 5: Add targets to CMakeLists**

Append to `cpp-lusearch/CMakeLists.txt`:

```cmake
# PostingsEnum — cursor over (docId, termFreq) pairs.
add_library(cpp_lusearch_postings_enum STATIC PostingsEnum.cpp)
target_include_directories(cpp_lusearch_postings_enum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_postings_enum PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_postings_enum PUBLIC cpp_lusearch_invindex)

# Update cpp_lusearch_terms to also link cpp_lusearch_postings_enum now that
# Terms::postings() returns a real SimplifiedInvIndexPostingsEnum.
target_link_libraries(cpp_lusearch_terms PUBLIC cpp_lusearch_postings_enum)

add_executable(cpp_lusearch_test_postings_enum test_postings_enum_main.cpp)
target_link_libraries(cpp_lusearch_test_postings_enum PRIVATE
    cpp_lusearch_postings_enum cpp_lusearch_terms)
target_compile_options(cpp_lusearch_test_postings_enum PRIVATE ${CPP_LUSEARCH_WARNINGS})
set_target_properties(cpp_lusearch_test_postings_enum PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME cpp_lusearch_postings_enum
         COMMAND cpp_lusearch_test_postings_enum
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_postings_enum PROPERTIES LABELS "unit")
```

- [ ] **Step 6: Build and run both Task 7 + Task 8 tests**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target \
    cpp_lusearch_test_terms cpp_lusearch_test_postings_enum 2>&1 | tail -5
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R 'cpp_lusearch_(terms|postings_enum)' --output-on-failure
```

Expected: both tests pass. Either they run with c-luindex's real index (prints "OK (walked N postings)") or both skip cleanly.

- [ ] **Step 7: Commit**

```bash
git add cpp-lusearch/PostingsEnum.hpp cpp-lusearch/PostingsEnum.cpp \
        cpp-lusearch/test_postings_enum_main.cpp \
        cpp-lusearch/Terms.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: PostingsEnum + wire Terms::postings to SimplifiedInvIndex"
```

---

## Task 9: Foundation smoke test in `cpp-lusearch/main.cpp`

**Files:**
- Modify: `cpp-lusearch/main.cpp` (currently the Phase 0 stub; extend to exercise the foundation)
- Modify: `cpp-lusearch/CMakeLists.txt`

Replace the Phase 0 stub with a main that actually loads an index, walks a few terms, and prints stats. This is the first "real work" cpp-lusearch does — proves the Phase α foundation end-to-end.

- [ ] **Step 1: Update `main.cpp`**

Overwrite `cpp-lusearch/main.cpp` with:

```cpp
#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include "SimplifiedInvIndex.hpp"
#include "Terms.hpp"
#include "PostingsEnum.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>

// Phase α: foundation-only. Loads a c-luindex index, prints stats, walks
// a few terms, exits. Phase β adds BM25 scoring; Phase γ adds QueryParser
// + IndexSearcher; Phase δ wires up the actual DaCapo-style output file.

static const char* preset_to_path(const char* size) {
    // For Phase α, the "input" is the index directory path.
    // c-luindex outputs to: c-luindex/index (small), c-luindex/index-default (default).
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

    std::fprintf(stderr, "cpp-lusearch Phase α: loading index from %s\n", args.input);

    std::shared_ptr<cpplusearch::SimplifiedInvIndex> idx;
    try {
        idx = cpplusearch::SimplifiedInvIndex::load(args.input);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Failed to load index: %s\n", e.what());
        return 1;
    }

    std::fprintf(stderr, "  num_terms=%d  num_docs=%d  sumTTF=%lld  avgDocLength=%.2f  norms=%s\n",
                 idx->numTerms(), idx->numDocs(),
                 static_cast<long long>(idx->sumTotalTermFreq()),
                 idx->avgDocLength(),
                 idx->norms() ? "present" : "absent");

    auto terms = std::make_shared<cpplusearch::SimplifiedInvIndexTerms>(idx);

    // Walk up to 3 sample terms and dump their posting lists (first 5 entries each).
    const auto& all = idx->allTerms();
    int sample = 0;
    for (const auto& te : all) {
        if (te.postings.size() < 2) continue;
        std::fprintf(stderr, "  term[%d] = \"%s\", %zu postings: ",
                     sample, te.term->utf8ToString().c_str(), te.postings.size());
        auto pe = terms->postings(*te.term);
        int walked = 0;
        while (pe->nextDoc() != cpplusearch::PostingsEnum::NO_MORE_DOCS && walked < 5) {
            std::fprintf(stderr, "(doc=%d,tf=%d) ", pe->docId(), pe->freq());
            walked++;
        }
        std::fprintf(stderr, "...\n");
        sample++;
        if (sample >= 3) break;
    }

    std::fprintf(stderr,
        "cpp-lusearch Phase α: foundation-layer smoke test OK.\n"
        "  Phase β adds IndexReader + BM25 scoring. Phase γ adds Query + QueryParser + IndexSearcher.\n");

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
```

- [ ] **Step 2: Update `cpp-lusearch/CMakeLists.txt`**

The `cpp_lusearch` executable now needs to link the foundation libraries. Find the `add_executable(cpp_lusearch ${CPP_LUSEARCH_SRCS})` block and update the linker line. The `cpp_lusearch_configure` function already links `cpp_common_alloc_track` + `cpp_common_mallinfo_check`; add the foundation libs afterward:

After the existing `add_executable(cpp_lusearch ...)` line, add:

```cmake
# Phase α: link the foundation layer into the main cpp_lusearch binary.
target_link_libraries(cpp_lusearch PRIVATE
    cpp_lusearch_terms cpp_lusearch_postings_enum cpp_lusearch_invindex
    cpp_common_lucene_term cpp_common_lucene_bytesref)
```

Do the same update for the allocator variants loop: after the `foreach(var ...)` block, add a sibling loop:

```cmake
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET cpp_lusearch_${var})
    target_link_libraries(cpp_lusearch_${var} PRIVATE
        cpp_lusearch_terms cpp_lusearch_postings_enum cpp_lusearch_invindex
        cpp_common_lucene_term cpp_common_lucene_bytesref)
  endif()
endforeach()
```

- [ ] **Step 3: Build and smoke-test**

```bash
cmake --build /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -j --target cpp_lusearch 2>&1 | tail -5
```

Expected: `Built target cpp_lusearch` clean.

Then run against the c-luindex small index (if it exists):

```bash
bin=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/cpp_lusearch
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
"$bin" -s small --alloc-stats 2>&1 | head -20
```

Expected output shape (exact numbers depend on c-luindex's corpus):

```
cpp-lusearch Phase α: loading index from ../c-luindex/index
  num_terms=XXXXX  num_docs=XXX  sumTTF=XXXXX  avgDocLength=XXX.XX  norms=present
  term[0] = "<word>", YY postings: (doc=0,tf=1) (doc=3,tf=2) ...
  ...
cpp-lusearch Phase α: foundation-layer smoke test OK.
alloc_count=XXXXXX alloc_bytes=XXXXXXX free_count=XXXXX
  bucket 0-16: XXXX
  ...
T3 unavailable; skipping agreement check    # (macOS; Linux shows T1/T3 drift)
```

If the binary errors "Failed to load index", either c-luindex's small index isn't built or `-s small` path is wrong. Build c-luindex's index as in Task 6 Step 5.

- [ ] **Step 4: Commit**

```bash
git add cpp-lusearch/main.cpp cpp-lusearch/CMakeLists.txt
git commit -m "cpp-lusearch: main.cpp foundation smoke test (load index + walk terms)"
```

---

## Task 10: Phase α final verification

**Files:** no code changes — pure validation.

- [ ] **Step 1: Clean rebuild scoped to cpp-* targets**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -5
cmake --build build -j --target \
    cpp_common_test_alloc_track cpp_common_test_mallinfo_check cpp_common_test_bench_driver \
    cpp_common_lucene_test_bytesref cpp_common_lucene_test_intsref \
    cpp_common_lucene_test_term cpp_common_lucene_test_priority_queue \
    cpp_lusearch_test_simplified_invindex cpp_lusearch_test_terms cpp_lusearch_test_postings_enum \
    cpp_lusearch \
    biojava_a1 biojava_a3 \
    cpp_biojava_a1_test_fasta cpp_biojava_a1_test_properties cpp_biojava_a1_test_formatter \
    cpp_biojava_a3_test_compound_interning \
    2>&1 | tail -10
```

Expected: all targets build cleanly. No warnings from Phase α files (BytesRef/IntsRef/Term/PriorityQueue/SimplifiedInvIndex/Terms/PostingsEnum/main).

- [ ] **Step 2: Run the full cpp-* unit-test suite**

```bash
ctest --test-dir /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/build -R 'cpp_' --output-on-failure 2>&1 | tail -20
```

Expected: all tests pass. Counts approximately:
- 3 cpp_common_* (from cpp-common extraction)
- 4 cpp_common_lucene_* (BytesRef, IntsRef, Term, PriorityQueue — new from Phase α)
- 3 cpp_lusearch_* (SimplifiedInvIndex, Terms, PostingsEnum — new from Phase α; 3 may skip if c-luindex small index absent)
- 3 cpp_biojava_a1_* + 1 cpp_biojava_a3_* = 4

Total: 14 test IDs. Either PASS or SKIP (for tests that need c-luindex's index) — no FAIL.

- [ ] **Step 3: Smoke-test the foundation binary against the small index**

```bash
# Ensure c-luindex small index exists (skip if we can't build it)
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
if [ -x c-luindex/luindex ] && [ ! -f c-luindex/index/index.bin ]; then
  (cd c-luindex && ./luindex -s small 2>&1 | tail -3) || true
fi

bin=/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch/cpp_lusearch
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch

"$bin" -s small 2>&1 | head -20
echo "---"
"$bin" -s small --alloc-stats 2>&1 | tail -15
```

Expected: binary loads c-luindex small index, prints `num_terms` / `num_docs` (non-zero) and 3 sample terms with posting walks. Alloc stats reasonable (thousands to tens of thousands of allocations).

If the small index isn't present and can't be built, this step may skip — the unit tests in Step 2 are the authoritative pass/fail.

- [ ] **Step 4: Verify pytest equivalence test still skips**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-lusearch
pytest -q test_lusearch_equivalence.py 2>&1 | tail -5
```

Expected: `12 skipped`, `0 failed` (Phase α doesn't implement search; skip still in effect until Phase δ).

- [ ] **Step 5: Git log summary**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
git log --oneline 838e748..HEAD
```

Expected: 9 commits (Tasks 1–9), plus any fix commits.

---

## Self-review — spec coverage

- **Design brief §9 Phase 1 (shared primitives):** BytesRef (Task 2), IntsRef (Task 3), Term (Task 4), PriorityQueue (Task 5) — covered. Document + `FieldInfos` / `ReaderUtil` / util helpers: deferred (Phase β will add if its tests need them).
- **Design brief §9 Phase 2 (inverted-index reader):** SimplifiedInvIndex (Task 6), Terms (Task 7), PostingsEnum (Task 8), main.cpp smoke test (Task 9) — covered.
- **L3 below-codec boundary:** SimplifiedInvIndex reads c-luindex's simplified format; no Lucene codec classes touched.
- **REACHABLE_SET.md §5 additional classes:** ArrayUtil/UnicodeUtil/BytesRefBuilder not needed by Phase α's concrete classes (no UTF-16↔UTF-8 roundtrips, no vector-backed hashmaps). Deferred per "add lazily" clause.
- **PORT_POLICY.md threshold:** `PriorityQueue::downHeap` (hot, 34 samples) is fully ported. `BytesRef::bytesEquals` / `compareTo` (hot transitively) fully ported. Cold methods on hot classes (e.g. `BytesRef::toString` verbose form) aren't ported at all — the header doesn't declare them. If Phase β needs them, it promotes them.

## Self-review — placeholder scan

- No `TBD`/`TODO`/`"fill in details"`.
- Every step has exact file paths and complete code.
- Task 7 Step 3 says `postings()` returns nullptr as a stub — Task 8 Step 4 replaces it with real logic. Documented so implementer knows it's intentional.

## Self-review — type consistency

- `namespace lucene { class BytesRef; class IntsRef; class Term; template<T> class PriorityQueue; }` — all shared primitives live in `namespace lucene`.
- `namespace cpplusearch { class SimplifiedInvIndex; class Terms; class PostingsEnum; }` — cpp-lusearch-local classes in `namespace cpplusearch`.
- `shared_ptr<BytesRef>` used consistently (Term::bytes, SimplifiedInvIndex::terms_[i].term).
- `int` used for doc counts / term counts per Lucene convention (not `size_t`). `int64_t` only for `sumTotalTermFreq` (Lucene's long).
- Target names: `cpp_common_lucene_<class>` for cpp-common/lucene/, `cpp_lusearch_<class>` for cpp-lusearch/. Tests follow `cpp_common_lucene_test_<class>` / `cpp_lusearch_test_<class>`.

## Open items intentionally deferred past Phase α

- **Document / Field** (stored-field retrieval) — Phase β adds this only if `Similarity.sloppyFreq` or `IndexReader.document()` needs it. The equivalence test doesn't compare doc text so it may stay deferred indefinitely.
- **ArrayUtil / UnicodeUtil / BytesRefBuilder** — add lazily in Phase β if any class there needs them.
- **Multi-thread safety of shared_ptr counters** — `track_allocs` atomics exist in cpp-common; Phase γ's 12-thread query pool will test them under real load.
- **`FieldInfos`, `SegmentInfo`, `TermStates`, `ReaderUtil`** — Phase β's `IndexReader` hierarchy decides which of these are transitively needed.
- **`CollectionStatistics` / `TermStatistics` data classes** — Phase β's BM25 scoring needs them; not needed by Phase α's foundation.
- **Integration with the pytest equivalence gate** — Phase δ unskips `test_lusearch_equivalence.py`.
