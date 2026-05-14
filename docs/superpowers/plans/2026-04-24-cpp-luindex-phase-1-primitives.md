# cpp-luindex Phase 1 — Shared Low-Level Primitives Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the shared low-level primitives in `cpp-common/lucene/` — Directory/IO abstractions, pools, `BytesRefHash`, `PackedInts` — that all higher Lucene layers (codec readers, codec writers, indexing chain) will sit on top of. This is Phase 1 of 9 in the `2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` spec.

**Architecture:** C++17 A3-style port of Lucene 9.7.0 primitives. Java classes → C++ classes held via `shared_ptr` + virtual dispatch. Java `int[]` / `byte[]` / `char[]` → C++ `std::vector<int>` / `std::vector<uint8_t>` / `std::vector<uint16_t>` or raw pointers when the Java code uses direct array access. Reference Java source is already vendored at `cpp-lusearch/upstream/lucene-9.7.0/`. The output is a static library `libcpp_lucene.a` linked by both `cpp-luindex` (future Phases 4-8) and `cpp-lusearch` (Phase 3 retrofit).

**Tech Stack:** C++17, CMake 3.16+, ctest, POSIX file I/O (`open`, `pread`, `pwrite`, `fsync`), zlib (for later CRC32 via `::crc32_z`; Phase 1 uses the identical CRC32 polynomial implemented inline). No external libraries beyond the standard library + zlib.

**Reference files:**
- Spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` (§3 scope, §4 fidelity rules, §6.1 Phase 1 exit criterion)
- Vendored Lucene source: `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/store/` and `.../util/`
- Existing cpp-common tree: `cpp-common/lucene/CMakeLists.txt`, `cpp-common/lucene/BytesRef.{hpp,cpp}`
- Phase α plan (for patterns to follow): `docs/superpowers/plans/2026-04-23-cpp-lusearch-phase-alpha.md`

**Fidelity rules** (from spec §4 — every task must honor these):
1. Java `class X` → `class X` held via `shared_ptr<X>`. Java primitive arrays stay primitive in C++. No `shared_ptr<Integer>`.
2. Java abstract classes + interfaces → C++ abstract classes with pure virtuals.
3. Java `final` fields → C++ `const` fields.
4. Java static singletons → Meyers function-local statics.
5. `LUCENE_ASSERT(cond, msg)` macro preserves every Java `assert`.
6. Exceptions: `lucene::IOException`, `lucene::CorruptIndexException`, etc. — custom `std::runtime_error` hierarchy.
7. Namespace `lucene::store`, `lucene::util`, `lucene::util::packed`.

---

## File structure after this plan

**Created in `cpp-common/lucene/store/`:**
- `DataInput.{hpp,cpp}` + `DataOutput.{hpp,cpp}` (abstract base read/write API)
- `IndexInput.{hpp,cpp}` + `IndexOutput.{hpp,cpp}` (abstract, adds seek/length/name)
- `IOContext.{hpp,cpp}` + `FlushInfo.hpp` + `MergeInfo.hpp`
- `BufferedIndexInput.{hpp,cpp}` + `BufferedIndexOutput.{hpp,cpp}`
- `BufferedChecksum.{hpp,cpp}` + `ChecksumIndexInput.{hpp,cpp}` + `BufferedChecksumIndexInput.{hpp,cpp}`
- `Lock.hpp` + `NoLockFactory.{hpp,cpp}` + `LockFactory.hpp`
- `Directory.{hpp,cpp}` + `BaseDirectory.{hpp,cpp}`
- `FSDirectory.{hpp,cpp}` + `NIOFSDirectory.{hpp,cpp}`
- `AlreadyClosedException.hpp` + `IOException.hpp` + `CorruptIndexException.hpp`

**Created in `cpp-common/lucene/util/`:**
- `ArrayUtil.{hpp,cpp}`
- `UnicodeUtil.{hpp,cpp}`
- `ByteBlockPool.{hpp,cpp}`
- `IntBlockPool.{hpp,cpp}`
- `BytesRefHash.{hpp,cpp}`
- `LuceneAssert.hpp` (the `LUCENE_ASSERT` macro)

**Created in `cpp-common/lucene/util/packed/`:**
- `PackedInts.{hpp,cpp}` (facade + Reader/Writer/Mutable abstract)
- `DirectReader.{hpp,cpp}` + `DirectWriter.{hpp,cpp}`
- `Packed64.{hpp,cpp}` (bit-packed storage, width 1..64)
- `MonotonicBlockPackedReader.{hpp,cpp}` + `MonotonicBlockPackedWriter.{hpp,cpp}`

**Created in `cpp-common/lucene/` (test binaries):**
- `test_data_io_main.cpp`
- `test_buffered_io_main.cpp`
- `test_checksum_io_main.cpp`
- `test_fs_directory_main.cpp`
- `test_array_util_main.cpp`
- `test_unicode_util_main.cpp`
- `test_byte_block_pool_main.cpp`
- `test_int_block_pool_main.cpp`
- `test_bytes_ref_hash_main.cpp`
- `test_packed_ints_main.cpp`
- `test_direct_packed_main.cpp`
- `test_monotonic_packed_main.cpp`

**Modified:**
- `cpp-common/lucene/CMakeLists.txt` (add store/, util/, util/packed/ subtrees; add test targets)
- `cpp-common/lucene/BytesRef.{hpp,cpp}` (extend — add `compareTo`, `deepCopyOf`, `utf8ToString`, `bytesEquals`)

**Not in Phase 1 (deferred to later phases):**
- `MMapDirectory` (available but not default per spec §9 risk 7; Phase 1 uses `NIOFSDirectory`)
- `PForUtil`, `ForUtil` (Phase 2 — bit-unpacked block decoders specific to Lucene90PostingsFormat)
- Codec abstracts (`Codec`, `PostingsFormat`, …) — Phase 2
- `CloseableThreadLocal` — deferred to Phase 2 when first needed

---

## Exit criterion (spec §6.1)

Phase 1 is done when all three hold:
1. `test_packed_ints_main` round-trips encoded int sequences at every width 1..64 for `PackedInts`, `DirectReader/Writer`, and `MonotonicBlockPackedReader/Writer`, byte-exact against hand-constructed byte streams.
2. `test_fs_directory_main` round-trips a file via `NIOFSDirectory` — create, write, close, open, read, verify bytes, delete.
3. `test_bytes_ref_hash_main` passes add/find/rehash with 10k unique random terms and 10k lookups.

`make test-cpp-lucene` runs all Phase 1 test binaries green.

---

## Task 1: Scaffold directories and CMake

**Files:**
- Create: `cpp-common/lucene/store/` (empty dir + `.gitkeep`)
- Create: `cpp-common/lucene/util/` (empty dir + `.gitkeep`)
- Create: `cpp-common/lucene/util/packed/` (empty dir + `.gitkeep`)
- Create: `cpp-common/lucene/LuceneAssert.hpp`
- Create: `cpp-common/lucene/IOException.hpp`
- Create: `cpp-common/lucene/CorruptIndexException.hpp`
- Create: `cpp-common/lucene/AlreadyClosedException.hpp`
- Modify: `cpp-common/lucene/CMakeLists.txt`

- [ ] **Step 1: Create directory scaffolding**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
mkdir -p cpp-common/lucene/store cpp-common/lucene/util/packed
touch cpp-common/lucene/store/.gitkeep cpp-common/lucene/util/.gitkeep cpp-common/lucene/util/packed/.gitkeep
```

- [ ] **Step 2: Create `LuceneAssert.hpp`**

Write to `cpp-common/lucene/LuceneAssert.hpp`:

```cpp
#pragma once

#include <cstdio>
#include <cstdlib>

// LUCENE_ASSERT mirrors Java's `assert cond : msg`.
// Enabled when -DLUCENE_ASSERT is passed to the compiler (debug builds).
// In release builds the expression is not evaluated.
#ifdef LUCENE_ASSERT
#  define LUCENE_ASSERT_MSG(cond, msg)                                          \
    do {                                                                        \
      if (!(cond)) {                                                            \
        std::fprintf(stderr,                                                    \
                     "LUCENE_ASSERT failed: %s\n  at %s:%d in %s\n  msg: %s\n", \
                     #cond, __FILE__, __LINE__, __func__, (msg));               \
        std::abort();                                                           \
      }                                                                         \
    } while (0)
#  define LUCENE_ASSERT_TRUE(cond) LUCENE_ASSERT_MSG(cond, "")
#else
#  define LUCENE_ASSERT_MSG(cond, msg) ((void)0)
#  define LUCENE_ASSERT_TRUE(cond) ((void)0)
#endif
```

- [ ] **Step 3: Create exception headers**

Write to `cpp-common/lucene/IOException.hpp`:

```cpp
#pragma once

#include <stdexcept>
#include <string>

namespace lucene {

class LuceneException : public std::runtime_error {
 public:
  explicit LuceneException(const std::string& msg) : std::runtime_error(msg) {}
};

class IOException : public LuceneException {
 public:
  explicit IOException(const std::string& msg) : LuceneException(msg) {}
};

class EOFException : public IOException {
 public:
  explicit EOFException(const std::string& msg) : IOException(msg) {}
};

class IllegalStateException : public LuceneException {
 public:
  explicit IllegalStateException(const std::string& msg) : LuceneException(msg) {}
};

class IllegalArgumentException : public LuceneException {
 public:
  explicit IllegalArgumentException(const std::string& msg) : LuceneException(msg) {}
};

class UnsupportedOperationException : public LuceneException {
 public:
  explicit UnsupportedOperationException(const std::string& msg) : LuceneException(msg) {}
};

}  // namespace lucene
```

Write to `cpp-common/lucene/CorruptIndexException.hpp`:

```cpp
#pragma once

#include "IOException.hpp"

namespace lucene {

class CorruptIndexException : public IOException {
 public:
  explicit CorruptIndexException(const std::string& msg) : IOException(msg) {}
};

class IndexFormatTooOldException : public IOException {
 public:
  explicit IndexFormatTooOldException(const std::string& msg) : IOException(msg) {}
};

class IndexFormatTooNewException : public IOException {
 public:
  explicit IndexFormatTooNewException(const std::string& msg) : IOException(msg) {}
};

}  // namespace lucene
```

Write to `cpp-common/lucene/AlreadyClosedException.hpp`:

```cpp
#pragma once

#include "IOException.hpp"

namespace lucene {

class AlreadyClosedException : public LuceneException {
 public:
  explicit AlreadyClosedException(const std::string& msg) : LuceneException(msg) {}
};

}  // namespace lucene
```

- [ ] **Step 4: Update `cpp-common/lucene/CMakeLists.txt`**

Read the current file first:

```bash
cat cpp-common/lucene/CMakeLists.txt
```

Then append (do NOT replace existing targets — this plan extends, not replaces):

```cmake
# ---------------------------------------------------------------
# Phase 1 primitives — Directory/IO + util + packed ints
# ---------------------------------------------------------------

# Populated incrementally by Tasks 2-18. Each task adds its sources.
# The final `libcpp_lucene_primitives` target is assembled in Task 19.
# Individual test_*_main binaries are also added by their respective tasks.

# Enforce assertions in Debug builds, off in Release:
target_compile_definitions(cpp_common_lucene PRIVATE
  $<$<CONFIG:Debug>:LUCENE_ASSERT>
)

# For any test_*_main we add, link zlib for CRC32:
find_package(ZLIB REQUIRED)
```

If `cpp_common_lucene` isn't the existing target name, substitute whatever name is already there (run `grep -n add_library cpp-common/lucene/CMakeLists.txt` to confirm).

- [ ] **Step 5: Verify the build still works (nothing should break)**

```bash
cd build && cmake .. && make cpp_common_lucene -j4 2>&1 | tail -20
```

Expected: builds clean; no source-file changes yet, just scaffolding.

- [ ] **Step 6: Commit**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
git add cpp-common/lucene/store cpp-common/lucene/util \
        cpp-common/lucene/LuceneAssert.hpp \
        cpp-common/lucene/IOException.hpp \
        cpp-common/lucene/CorruptIndexException.hpp \
        cpp-common/lucene/AlreadyClosedException.hpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene: scaffold Phase 1 directories + exception hierarchy"
```

---

## Task 2: `DataInput` and `DataOutput` abstract

**Files:**
- Create: `cpp-common/lucene/store/DataInput.{hpp,cpp}`
- Create: `cpp-common/lucene/store/DataOutput.{hpp,cpp}`
- Create: `cpp-common/lucene/test_data_io_main.cpp`

**Reference Java:** `cpp-lusearch/upstream/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/store/DataInput.java`, `.../DataOutput.java`. Read these first. The methods to port: `readByte`, `readBytes`, `readShort`, `readInt`, `readLong`, `readVInt`, `readVLong`, `readString`, `readSetOfStrings`, `readMapOfStrings`, `readZInt`, `readZLong` for DataInput; mirror set for DataOutput. Skip `readMapOfStrings`/`readSetOfStrings` (Phase 1 not needed); everything else is required.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_data_io_main.cpp`:

```cpp
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace lucene::store {

// Test helper: in-memory DataInput/DataOutput backed by a shared byte buffer.
class MemoryDataOutput : public DataOutput {
 public:
  std::vector<uint8_t> bytes;
  void writeByte(uint8_t b) override { bytes.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    bytes.insert(bytes.end(), src, src + len);
  }
};

class MemoryDataInput : public DataInput {
 public:
  const std::vector<uint8_t>& bytes;
  size_t pos = 0;
  explicit MemoryDataInput(const std::vector<uint8_t>& b) : bytes(b) {}
  uint8_t readByte() override {
    if (pos >= bytes.size()) throw EOFException("MemoryDataInput EOF");
    return bytes[pos++];
  }
  void readBytes(uint8_t* dst, size_t len) override {
    if (pos + len > bytes.size()) throw EOFException("MemoryDataInput EOF");
    std::memcpy(dst, bytes.data() + pos, len);
    pos += len;
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<MemoryDataInput>(bytes);
    c->pos = pos;
    return c;
  }
};

}  // namespace lucene::store

using namespace lucene::store;

static void test_byte_roundtrip() {
  MemoryDataOutput out;
  for (int i = 0; i < 256; i++) out.writeByte(static_cast<uint8_t>(i));
  MemoryDataInput in(out.bytes);
  for (int i = 0; i < 256; i++) assert(in.readByte() == static_cast<uint8_t>(i));
}

static void test_int_roundtrip() {
  MemoryDataOutput out;
  int32_t values[] = {0, 1, -1, 0x7FFFFFFF, -0x80000000, 0xABCDEF01};
  for (int32_t v : values) out.writeInt(v);
  MemoryDataInput in(out.bytes);
  for (int32_t v : values) assert(in.readInt() == v);
  assert(out.bytes.size() == sizeof(values));  // exactly 4 bytes each
}

static void test_long_roundtrip() {
  MemoryDataOutput out;
  int64_t values[] = {0LL, 1LL, -1LL, 0x7FFFFFFFFFFFFFFFLL,
                      static_cast<int64_t>(0x8000000000000000LL), 0xFEEDFACEBEEFCAFELL};
  for (int64_t v : values) out.writeLong(v);
  MemoryDataInput in(out.bytes);
  for (int64_t v : values) assert(in.readLong() == v);
}

static void test_vint_roundtrip() {
  // Lucene writes VInt as 7-bit little-endian groups with MSB=1 meaning "more bytes follow".
  // 0 is 1 byte; 128 is 2 bytes (0x80 0x01); Integer.MAX_VALUE is 5 bytes.
  MemoryDataOutput out;
  int32_t values[] = {0, 1, 127, 128, 16383, 16384, 0x7FFFFFFF};
  for (int32_t v : values) out.writeVInt(v);

  // Known-good wire format for VInt encoding (hand-computed):
  //   0 -> {0x00}
  //   1 -> {0x01}
  //   127 -> {0x7F}
  //   128 -> {0x80 0x01}
  //   16383 -> {0xFF 0x7F}
  //   16384 -> {0x80 0x80 0x01}
  //   0x7FFFFFFF -> {0xFF 0xFF 0xFF 0xFF 0x07}
  std::vector<uint8_t> expected = {0x00, 0x01, 0x7F, 0x80, 0x01, 0xFF, 0x7F,
                                    0x80, 0x80, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x07};
  assert(out.bytes == expected);

  MemoryDataInput in(out.bytes);
  for (int32_t v : values) assert(in.readVInt() == v);
}

static void test_vlong_roundtrip() {
  MemoryDataOutput out;
  int64_t values[] = {0LL, 1LL, 127LL, 128LL, 0x7FFFFFFFFFFFFFFFLL};
  for (int64_t v : values) out.writeVLong(v);
  MemoryDataInput in(out.bytes);
  for (int64_t v : values) assert(in.readVLong() == v);
}

static void test_string_roundtrip() {
  MemoryDataOutput out;
  out.writeString("");
  out.writeString("hello");
  out.writeString("λucene unicode ✓");
  MemoryDataInput in(out.bytes);
  assert(in.readString() == "");
  assert(in.readString() == "hello");
  assert(in.readString() == "λucene unicode ✓");
}

static void test_short_roundtrip() {
  MemoryDataOutput out;
  int16_t values[] = {0, 1, -1, 32767, -32768, 0x0ABC};
  for (int16_t v : values) out.writeShort(v);
  MemoryDataInput in(out.bytes);
  for (int16_t v : values) assert(in.readShort() == v);
  assert(out.bytes.size() == sizeof(values));
}

int main() {
  test_byte_roundtrip();
  test_short_roundtrip();
  test_int_roundtrip();
  test_long_roundtrip();
  test_vint_roundtrip();
  test_vlong_roundtrip();
  test_string_roundtrip();
  std::printf("test_data_io_main: all 7 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Run test to verify it fails at link/compile**

```bash
cd build && cmake .. && make test_data_io_main 2>&1 | tail -10
```

Expected: compile or link failure — `DataInput.hpp` / `DataOutput.hpp` don't exist yet.

- [ ] **Step 3: Write `DataOutput.hpp`**

Write to `cpp-common/lucene/store/DataOutput.hpp`:

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace lucene::store {

class DataOutput {
 public:
  virtual ~DataOutput() = default;

  // Pure virtual — subclasses implement byte sink.
  virtual void writeByte(uint8_t b) = 0;
  virtual void writeBytes(const uint8_t* src, size_t len) = 0;

  // Concrete: built on writeByte / writeBytes. Big-endian on wire per Lucene.
  void writeShort(int16_t v);
  void writeInt(int32_t v);
  void writeLong(int64_t v);

  // Variable-length encodings (7-bit groups, MSB continuation, little-endian groups).
  // VInt: up to 5 bytes (32 bits / 7 = 4.57). VLong: up to 9 bytes (63 bits / 7 = 9).
  // Only non-negative values encode compactly; negatives use full 5/10 bytes.
  void writeVInt(int32_t v);
  void writeVLong(int64_t v);

  // ZInt/ZLong: zigzag-encoded (sign-folded) for better compaction of small negatives.
  void writeZInt(int32_t v);
  void writeZLong(int64_t v);

  // String: writeVInt(utf8_byte_length) followed by the UTF-8 bytes.
  void writeString(std::string_view s);
};

}  // namespace lucene::store
```

- [ ] **Step 4: Write `DataOutput.cpp`**

Write to `cpp-common/lucene/store/DataOutput.cpp`:

```cpp
#include "DataOutput.hpp"

namespace lucene::store {

void DataOutput::writeShort(int16_t v) {
  writeByte(static_cast<uint8_t>((v >> 8) & 0xFF));
  writeByte(static_cast<uint8_t>(v & 0xFF));
}

void DataOutput::writeInt(int32_t v) {
  writeByte(static_cast<uint8_t>((v >> 24) & 0xFF));
  writeByte(static_cast<uint8_t>((v >> 16) & 0xFF));
  writeByte(static_cast<uint8_t>((v >> 8) & 0xFF));
  writeByte(static_cast<uint8_t>(v & 0xFF));
}

void DataOutput::writeLong(int64_t v) {
  writeInt(static_cast<int32_t>(v >> 32));
  writeInt(static_cast<int32_t>(v & 0xFFFFFFFFLL));
}

void DataOutput::writeVInt(int32_t v) {
  uint32_t u = static_cast<uint32_t>(v);
  while ((u & ~0x7FU) != 0) {
    writeByte(static_cast<uint8_t>((u & 0x7FU) | 0x80U));
    u >>= 7;
  }
  writeByte(static_cast<uint8_t>(u));
}

void DataOutput::writeVLong(int64_t v) {
  // Lucene's writeVLong throws IllegalArgumentException on negative; for Phase 1
  // we accept negative (encoded as 10 bytes) and let callers decide. Lucene's
  // own DataOutput.writeVLong has a negative-value guard; add it later if a
  // caller needs strict fidelity.
  uint64_t u = static_cast<uint64_t>(v);
  while ((u & ~0x7FULL) != 0) {
    writeByte(static_cast<uint8_t>((u & 0x7FULL) | 0x80ULL));
    u >>= 7;
  }
  writeByte(static_cast<uint8_t>(u));
}

void DataOutput::writeZInt(int32_t v) {
  // Zigzag: (v << 1) ^ (v >> 31)
  uint32_t z = (static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31);
  writeVInt(static_cast<int32_t>(z));
}

void DataOutput::writeZLong(int64_t v) {
  uint64_t z = (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63);
  writeVLong(static_cast<int64_t>(z));
}

void DataOutput::writeString(std::string_view s) {
  // Lucene writes the UTF-8 byte length as VInt, then the bytes. std::string
  // is already UTF-8 by convention; callers are responsible for valid UTF-8.
  writeVInt(static_cast<int32_t>(s.size()));
  if (!s.empty()) {
    writeBytes(reinterpret_cast<const uint8_t*>(s.data()), s.size());
  }
}

}  // namespace lucene::store
```

- [ ] **Step 5: Write `DataInput.hpp`**

Write to `cpp-common/lucene/store/DataInput.hpp`:

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "../IOException.hpp"

namespace lucene::store {

class DataInput {
 public:
  virtual ~DataInput() = default;

  virtual uint8_t readByte() = 0;
  virtual void readBytes(uint8_t* dst, size_t len) = 0;
  virtual std::shared_ptr<DataInput> clone() const = 0;

  int16_t readShort();
  int32_t readInt();
  int64_t readLong();
  int32_t readVInt();
  int64_t readVLong();
  int32_t readZInt();
  int64_t readZLong();
  std::string readString();

  // Skip n bytes. Default impl reads into a scratch buffer; subclasses may override.
  virtual void skipBytes(size_t n);
};

}  // namespace lucene::store
```

- [ ] **Step 6: Write `DataInput.cpp`**

Write to `cpp-common/lucene/store/DataInput.cpp`:

```cpp
#include "DataInput.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace lucene::store {

int16_t DataInput::readShort() {
  uint8_t hi = readByte();
  uint8_t lo = readByte();
  return static_cast<int16_t>((hi << 8) | lo);
}

int32_t DataInput::readInt() {
  uint8_t b0 = readByte();
  uint8_t b1 = readByte();
  uint8_t b2 = readByte();
  uint8_t b3 = readByte();
  return (static_cast<int32_t>(b0) << 24) | (static_cast<int32_t>(b1) << 16) |
         (static_cast<int32_t>(b2) << 8) | static_cast<int32_t>(b3);
}

int64_t DataInput::readLong() {
  int64_t hi = static_cast<uint32_t>(readInt());
  int64_t lo = static_cast<uint32_t>(readInt());
  return (hi << 32) | lo;
}

int32_t DataInput::readVInt() {
  uint32_t result = 0;
  int shift = 0;
  for (int i = 0; i < 5; i++) {
    uint8_t b = readByte();
    result |= static_cast<uint32_t>(b & 0x7F) << shift;
    if ((b & 0x80) == 0) return static_cast<int32_t>(result);
    shift += 7;
  }
  throw IOException("readVInt: invalid encoding (>5 bytes)");
}

int64_t DataInput::readVLong() {
  uint64_t result = 0;
  int shift = 0;
  for (int i = 0; i < 10; i++) {
    uint8_t b = readByte();
    result |= static_cast<uint64_t>(b & 0x7F) << shift;
    if ((b & 0x80) == 0) return static_cast<int64_t>(result);
    shift += 7;
  }
  throw IOException("readVLong: invalid encoding (>10 bytes)");
}

int32_t DataInput::readZInt() {
  uint32_t z = static_cast<uint32_t>(readVInt());
  return static_cast<int32_t>((z >> 1) ^ -static_cast<int32_t>(z & 1));
}

int64_t DataInput::readZLong() {
  uint64_t z = static_cast<uint64_t>(readVLong());
  return static_cast<int64_t>((z >> 1) ^ -static_cast<int64_t>(z & 1));
}

std::string DataInput::readString() {
  int32_t len = readVInt();
  if (len < 0) throw IOException("readString: negative length");
  std::string s(len, '\0');
  if (len > 0) readBytes(reinterpret_cast<uint8_t*>(s.data()), len);
  return s;
}

void DataInput::skipBytes(size_t n) {
  std::array<uint8_t, 1024> scratch{};
  while (n > 0) {
    size_t chunk = std::min(n, scratch.size());
    readBytes(scratch.data(), chunk);
    n -= chunk;
  }
}

}  // namespace lucene::store
```

- [ ] **Step 7: Add sources + test target to CMakeLists.txt**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/DataInput.cpp
  store/DataOutput.cpp
)

add_executable(test_data_io_main test_data_io_main.cpp)
target_link_libraries(test_data_io_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.data_io COMMAND test_data_io_main)
```

- [ ] **Step 8: Build + run test**

```bash
cd build && cmake .. && make test_data_io_main -j4 && ./cpp-common/lucene/test_data_io_main
```

Expected: `test_data_io_main: all 7 tests passed`

- [ ] **Step 9: Commit**

```bash
git add cpp-common/lucene/store/DataInput.{hpp,cpp} \
        cpp-common/lucene/store/DataOutput.{hpp,cpp} \
        cpp-common/lucene/test_data_io_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: DataInput + DataOutput (Phase 1 Task 2)"
```

---

## Task 3: `IndexInput` and `IndexOutput` abstract, `IOContext` value type

**Files:**
- Create: `cpp-common/lucene/store/IndexInput.{hpp,cpp}`
- Create: `cpp-common/lucene/store/IndexOutput.{hpp,cpp}`
- Create: `cpp-common/lucene/store/IOContext.{hpp,cpp}`
- Create: `cpp-common/lucene/store/FlushInfo.hpp`
- Create: `cpp-common/lucene/store/MergeInfo.hpp`

**Reference Java:** `upstream/.../store/IndexInput.java`, `IndexOutput.java`, `IOContext.java`, `FlushInfo.java`, `MergeInfo.java`. `IndexInput` extends `DataInput` with `getFilePointer`, `seek`, `length`, `slice`, `getName`. `IndexOutput` extends `DataOutput` with `getFilePointer`, `getChecksum`, `getName`. `IOContext` is an enum-keyed config struct.

- [ ] **Step 1: Write `IOContext.hpp`**

Write to `cpp-common/lucene/store/IOContext.hpp`:

```cpp
#pragma once

#include <memory>

namespace lucene::store {

class FlushInfo;
class MergeInfo;

class IOContext {
 public:
  enum class Context { MERGE, READ, FLUSH, DEFAULT };

  const Context context;
  const std::shared_ptr<const MergeInfo> mergeInfo;
  const std::shared_ptr<const FlushInfo> flushInfo;
  const bool readOnce;
  const bool load;  // if true, ask for a load-into-memory hint (MMap only)

  IOContext();  // DEFAULT, no hints
  explicit IOContext(Context c);
  IOContext(std::shared_ptr<const MergeInfo> m);   // MERGE
  IOContext(std::shared_ptr<const FlushInfo> f);   // FLUSH
  IOContext(Context c, std::shared_ptr<const MergeInfo> m,
            std::shared_ptr<const FlushInfo> f, bool readOnce, bool load);

  static const IOContext& DEFAULT_CTX();
  static const IOContext& READ_CTX();
  static const IOContext& READONCE_CTX();
};

}  // namespace lucene::store
```

- [ ] **Step 2: Write `IOContext.cpp`**

Write to `cpp-common/lucene/store/IOContext.cpp`:

```cpp
#include "IOContext.hpp"

#include <stdexcept>

#include "../IOException.hpp"
#include "FlushInfo.hpp"
#include "MergeInfo.hpp"

namespace lucene::store {

IOContext::IOContext()
    : context(Context::DEFAULT), mergeInfo(nullptr), flushInfo(nullptr),
      readOnce(false), load(false) {}

IOContext::IOContext(Context c)
    : context(c), mergeInfo(nullptr), flushInfo(nullptr), readOnce(false), load(false) {
  if (c == Context::MERGE || c == Context::FLUSH) {
    throw IllegalArgumentException(
        "IOContext(Context) constructor can only be used for READ/DEFAULT");
  }
}

IOContext::IOContext(std::shared_ptr<const MergeInfo> m)
    : context(Context::MERGE), mergeInfo(std::move(m)), flushInfo(nullptr),
      readOnce(false), load(false) {
  if (!mergeInfo) throw IllegalArgumentException("MergeInfo must not be null");
}

IOContext::IOContext(std::shared_ptr<const FlushInfo> f)
    : context(Context::FLUSH), mergeInfo(nullptr), flushInfo(std::move(f)),
      readOnce(false), load(false) {
  if (!flushInfo) throw IllegalArgumentException("FlushInfo must not be null");
}

IOContext::IOContext(Context c, std::shared_ptr<const MergeInfo> m,
                     std::shared_ptr<const FlushInfo> f, bool readOnce_, bool load_)
    : context(c), mergeInfo(std::move(m)), flushInfo(std::move(f)),
      readOnce(readOnce_), load(load_) {}

const IOContext& IOContext::DEFAULT_CTX() {
  static const IOContext ctx;
  return ctx;
}

const IOContext& IOContext::READ_CTX() {
  static const IOContext ctx(Context::READ);
  return ctx;
}

const IOContext& IOContext::READONCE_CTX() {
  static const IOContext ctx(Context::READ, nullptr, nullptr, /*readOnce*/ true,
                             /*load*/ false);
  return ctx;
}

}  // namespace lucene::store
```

- [ ] **Step 3: Write `FlushInfo.hpp` and `MergeInfo.hpp`**

Write to `cpp-common/lucene/store/FlushInfo.hpp`:

```cpp
#pragma once

#include <cstdint>

namespace lucene::store {

// Hint for flush IO sizing. Matches Java's FlushInfo record-class.
struct FlushInfo {
  const int32_t numDocs;
  const int64_t estimatedSegmentSize;
  FlushInfo(int32_t n, int64_t sz) : numDocs(n), estimatedSegmentSize(sz) {}
};

}  // namespace lucene::store
```

Write to `cpp-common/lucene/store/MergeInfo.hpp`:

```cpp
#pragma once

#include <cstdint>

namespace lucene::store {

struct MergeInfo {
  const int32_t totalMaxDoc;
  const int64_t estimatedMergeBytes;
  const bool isExternal;
  const int32_t mergeMaxNumSegments;

  MergeInfo(int32_t d, int64_t sz, bool ext, int32_t maxSegs)
      : totalMaxDoc(d), estimatedMergeBytes(sz), isExternal(ext),
        mergeMaxNumSegments(maxSegs) {}
};

}  // namespace lucene::store
```

- [ ] **Step 4: Write `IndexInput.hpp`**

Write to `cpp-common/lucene/store/IndexInput.hpp`:

```cpp
#pragma once

#include <memory>
#include <string>

#include "DataInput.hpp"

namespace lucene::store {

class IndexInput : public DataInput {
 public:
  const std::string resourceDescription;  // "name" in Java; purely for error messages

  explicit IndexInput(std::string resourceDesc)
      : resourceDescription(std::move(resourceDesc)) {}

  virtual int64_t getFilePointer() const = 0;
  virtual void seek(int64_t pos) = 0;
  virtual int64_t length() const = 0;

  virtual std::shared_ptr<IndexInput> slice(const std::string& sliceDesc,
                                            int64_t offset, int64_t len) = 0;

  // clone() returns a DataInput in the parent; override to return IndexInput.
  std::shared_ptr<DataInput> clone() const override = 0;

  const std::string& getName() const { return resourceDescription; }

  // close() must be called before destruction; destructor logs-and-swallows.
  virtual void close() = 0;
};

}  // namespace lucene::store
```

- [ ] **Step 5: Write `IndexInput.cpp` (empty — all methods pure virtual)**

Write to `cpp-common/lucene/store/IndexInput.cpp`:

```cpp
#include "IndexInput.hpp"
// All methods are pure virtual; this .cpp exists only to host the vtable.
```

- [ ] **Step 6: Write `IndexOutput.hpp`**

Write to `cpp-common/lucene/store/IndexOutput.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <string>

#include "DataOutput.hpp"

namespace lucene::store {

class IndexOutput : public DataOutput {
 public:
  const std::string resourceDescription;
  const std::string name;

  IndexOutput(std::string resourceDesc, std::string n)
      : resourceDescription(std::move(resourceDesc)), name(std::move(n)) {}

  virtual int64_t getFilePointer() const = 0;
  virtual int64_t getChecksum() const = 0;  // CRC32 of all bytes written so far
  virtual void close() = 0;

  const std::string& getName() const { return name; }
};

}  // namespace lucene::store
```

- [ ] **Step 7: Write `IndexOutput.cpp`**

Write to `cpp-common/lucene/store/IndexOutput.cpp`:

```cpp
#include "IndexOutput.hpp"
// All methods pure virtual; .cpp only for vtable.
```

- [ ] **Step 8: Add to CMakeLists.txt**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/IndexInput.cpp
  store/IndexOutput.cpp
  store/IOContext.cpp
)
```

- [ ] **Step 9: Build to verify headers compile**

```bash
cd build && cmake .. && make cpp_common_lucene -j4 2>&1 | tail -10
```

Expected: clean build. No test yet — these are abstracts, exercised when concrete subclasses land.

- [ ] **Step 10: Commit**

```bash
git add cpp-common/lucene/store/IndexInput.{hpp,cpp} \
        cpp-common/lucene/store/IndexOutput.{hpp,cpp} \
        cpp-common/lucene/store/IOContext.{hpp,cpp} \
        cpp-common/lucene/store/FlushInfo.hpp \
        cpp-common/lucene/store/MergeInfo.hpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: IndexInput + IndexOutput + IOContext (Phase 1 Task 3)"
```

---

## Task 4: `BufferedIndexInput` + `BufferedIndexOutput`

**Files:**
- Create: `cpp-common/lucene/store/BufferedIndexInput.{hpp,cpp}`
- Create: `cpp-common/lucene/store/BufferedIndexOutput.{hpp,cpp}`
- Create: `cpp-common/lucene/test_buffered_io_main.cpp`

**Reference Java:** `upstream/.../store/BufferedIndexInput.java` and `BufferedIndexOutput.java`. These are abstract subclasses that add an internal byte buffer; concrete subclasses (e.g., `NIOFSDirectory`'s input) implement `readInternal(long offset, ...)` and `writeInternal(long offset, ...)`. Default buffer size: 1024 bytes (Java `BufferedIndexInput.BUFFER_SIZE`); context-specific sizes come from `IOContext` — for Phase 1, hard-code 1024 and parameterize later.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_buffered_io_main.cpp`:

```cpp
#include "store/BufferedIndexInput.hpp"
#include "store/BufferedIndexOutput.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace lucene::store {

// Test harness: a BufferedIndexOutput that writes to an in-memory vector,
// and a BufferedIndexInput that reads from the same vector.
class VectorOutput : public BufferedIndexOutput {
 public:
  std::vector<uint8_t> sink;
  explicit VectorOutput(std::string name) : BufferedIndexOutput(name, name) {}
  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    if (static_cast<int64_t>(sink.size()) < pos + static_cast<int64_t>(len)) {
      sink.resize(pos + len);
    }
    std::memcpy(sink.data() + pos, buf, len);
  }
  void close() override { flush(); }
};

class VectorInput : public BufferedIndexInput {
 public:
  const std::vector<uint8_t>& src;
  explicit VectorInput(const std::vector<uint8_t>& s, std::string name)
      : BufferedIndexInput(name), src(s) {}
  void readInternal(int64_t pos, uint8_t* buf, size_t len) override {
    if (pos + static_cast<int64_t>(len) > static_cast<int64_t>(src.size())) {
      throw EOFException("VectorInput EOF");
    }
    std::memcpy(buf, src.data() + pos, len);
  }
  int64_t length() const override { return static_cast<int64_t>(src.size()); }
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw UnsupportedOperationException("VectorInput.slice not implemented in test");
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<VectorInput>(src, resourceDescription);
    c->seek(const_cast<VectorInput*>(this)->getFilePointer());
    return c;
  }
  void close() override {}
};

}  // namespace lucene::store

using namespace lucene::store;

static void test_spanning_reads() {
  // Write 10000 ints, then read them back. Exercises buffer refill on boundary.
  VectorOutput out("test");
  for (int i = 0; i < 10000; i++) out.writeInt(i);
  out.close();

  VectorInput in(out.sink, "test");
  for (int i = 0; i < 10000; i++) assert(in.readInt() == i);
}

static void test_seek() {
  VectorOutput out("test");
  for (int i = 0; i < 1000; i++) out.writeInt(i);
  out.close();

  VectorInput in(out.sink, "test");
  in.seek(500 * 4);
  assert(in.readInt() == 500);
  in.seek(0);
  assert(in.readInt() == 0);
  in.seek(999 * 4);
  assert(in.readInt() == 999);
}

static void test_file_pointer_progresses() {
  VectorOutput out("test");
  assert(out.getFilePointer() == 0);
  out.writeByte(0xAB);
  assert(out.getFilePointer() == 1);
  out.writeInt(0xCAFEBABE);
  assert(out.getFilePointer() == 5);
  out.close();

  VectorInput in(out.sink, "test");
  assert(in.getFilePointer() == 0);
  assert(in.readByte() == 0xAB);
  assert(in.getFilePointer() == 1);
  assert(in.readInt() == static_cast<int32_t>(0xCAFEBABE));
  assert(in.getFilePointer() == 5);
}

int main() {
  test_spanning_reads();
  test_seek();
  test_file_pointer_progresses();
  std::printf("test_buffered_io_main: all 3 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd build && cmake .. && make test_buffered_io_main 2>&1 | tail -10
```

Expected: compile failure — `BufferedIndexInput.hpp` / `BufferedIndexOutput.hpp` missing.

- [ ] **Step 3: Write `BufferedIndexInput.hpp`**

Write to `cpp-common/lucene/store/BufferedIndexInput.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "IndexInput.hpp"

namespace lucene::store {

class BufferedIndexInput : public IndexInput {
 public:
  static constexpr size_t BUFFER_SIZE = 1024;  // Phase 1: fixed; parameterize via IOContext later

  explicit BufferedIndexInput(std::string resourceDesc, size_t bufferSize = BUFFER_SIZE);

  uint8_t readByte() override;
  void readBytes(uint8_t* dst, size_t len) override;
  int64_t getFilePointer() const override;
  void seek(int64_t pos) override;

  // Subclasses implement the actual byte source.
  virtual void readInternal(int64_t pos, uint8_t* buf, size_t len) = 0;

 protected:
  std::vector<uint8_t> buffer;
  int64_t bufferStart = 0;   // file position corresponding to buffer[0]
  size_t bufferPos = 0;      // cursor inside buffer
  size_t bufferLen = 0;      // valid bytes in buffer (<= buffer.size())

  void refill();
};

}  // namespace lucene::store
```

- [ ] **Step 4: Write `BufferedIndexInput.cpp`**

Write to `cpp-common/lucene/store/BufferedIndexInput.cpp`:

```cpp
#include "BufferedIndexInput.hpp"

#include <algorithm>
#include <cstring>

namespace lucene::store {

BufferedIndexInput::BufferedIndexInput(std::string resourceDesc, size_t bufferSize)
    : IndexInput(std::move(resourceDesc)), buffer(bufferSize) {}

uint8_t BufferedIndexInput::readByte() {
  if (bufferPos >= bufferLen) refill();
  return buffer[bufferPos++];
}

void BufferedIndexInput::readBytes(uint8_t* dst, size_t len) {
  // Drain from buffer first.
  size_t avail = bufferLen - bufferPos;
  if (len <= avail) {
    std::memcpy(dst, buffer.data() + bufferPos, len);
    bufferPos += len;
    return;
  }
  if (avail > 0) {
    std::memcpy(dst, buffer.data() + bufferPos, avail);
    dst += avail;
    len -= avail;
    bufferPos += avail;
  }

  // For large reads, bypass the buffer and go directly to readInternal.
  if (len >= buffer.size()) {
    int64_t pos = bufferStart + static_cast<int64_t>(bufferPos);
    readInternal(pos, dst, len);
    bufferStart = pos + static_cast<int64_t>(len);
    bufferPos = 0;
    bufferLen = 0;
    return;
  }

  // Small tail: refill and copy.
  refill();
  if (bufferLen < len) throw EOFException("BufferedIndexInput.readBytes short read");
  std::memcpy(dst, buffer.data(), len);
  bufferPos = len;
}

int64_t BufferedIndexInput::getFilePointer() const {
  return bufferStart + static_cast<int64_t>(bufferPos);
}

void BufferedIndexInput::seek(int64_t pos) {
  if (pos >= bufferStart && pos < bufferStart + static_cast<int64_t>(bufferLen)) {
    // Within current buffer — cheap.
    bufferPos = static_cast<size_t>(pos - bufferStart);
  } else {
    bufferStart = pos;
    bufferPos = 0;
    bufferLen = 0;  // force refill on next read
  }
}

void BufferedIndexInput::refill() {
  int64_t start = bufferStart + static_cast<int64_t>(bufferPos);
  int64_t fileLen = length();
  int64_t remaining = fileLen - start;
  if (remaining <= 0) throw EOFException("BufferedIndexInput.refill past EOF");
  size_t toRead = std::min(buffer.size(), static_cast<size_t>(remaining));
  readInternal(start, buffer.data(), toRead);
  bufferStart = start;
  bufferPos = 0;
  bufferLen = toRead;
}

}  // namespace lucene::store
```

- [ ] **Step 5: Write `BufferedIndexOutput.hpp`**

Write to `cpp-common/lucene/store/BufferedIndexOutput.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <vector>

#include "IndexOutput.hpp"

namespace lucene::store {

class BufferedIndexOutput : public IndexOutput {
 public:
  static constexpr size_t BUFFER_SIZE = 16384;  // Java DEFAULT_BUFFER_SIZE

  BufferedIndexOutput(std::string resourceDesc, std::string name,
                      size_t bufferSize = BUFFER_SIZE);

  void writeByte(uint8_t b) override;
  void writeBytes(const uint8_t* src, size_t len) override;
  int64_t getFilePointer() const override;
  int64_t getChecksum() const override;

  virtual void writeInternal(int64_t pos, const uint8_t* buf, size_t len) = 0;

  void flush();

 protected:
  std::vector<uint8_t> buffer;
  size_t bufferPos = 0;
  int64_t filePos = 0;  // total bytes written including buffered
  uint32_t crc = 0;     // CRC32 running checksum (Phase 1 placeholder — wired up in Task 6)
};

}  // namespace lucene::store
```

- [ ] **Step 6: Write `BufferedIndexOutput.cpp`**

Write to `cpp-common/lucene/store/BufferedIndexOutput.cpp`:

```cpp
#include "BufferedIndexOutput.hpp"

#include <cstring>

namespace lucene::store {

BufferedIndexOutput::BufferedIndexOutput(std::string resourceDesc, std::string name,
                                         size_t bufferSize)
    : IndexOutput(std::move(resourceDesc), std::move(name)), buffer(bufferSize) {}

void BufferedIndexOutput::writeByte(uint8_t b) {
  if (bufferPos >= buffer.size()) flush();
  buffer[bufferPos++] = b;
  filePos++;
}

void BufferedIndexOutput::writeBytes(const uint8_t* src, size_t len) {
  // If the incoming write is larger than the buffer, flush and write-through.
  if (bufferPos + len > buffer.size()) {
    flush();
    if (len >= buffer.size()) {
      writeInternal(filePos, src, len);
      filePos += len;
      return;
    }
  }
  std::memcpy(buffer.data() + bufferPos, src, len);
  bufferPos += len;
  filePos += len;
}

void BufferedIndexOutput::flush() {
  if (bufferPos == 0) return;
  writeInternal(filePos - static_cast<int64_t>(bufferPos), buffer.data(), bufferPos);
  bufferPos = 0;
}

int64_t BufferedIndexOutput::getFilePointer() const { return filePos; }

int64_t BufferedIndexOutput::getChecksum() const { return static_cast<int64_t>(crc); }

}  // namespace lucene::store
```

- [ ] **Step 7: Add to CMakeLists.txt**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/BufferedIndexInput.cpp
  store/BufferedIndexOutput.cpp
)

add_executable(test_buffered_io_main test_buffered_io_main.cpp)
target_link_libraries(test_buffered_io_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.buffered_io COMMAND test_buffered_io_main)
```

- [ ] **Step 8: Build + run test**

```bash
cd build && cmake .. && make test_buffered_io_main -j4 && ./cpp-common/lucene/test_buffered_io_main
```

Expected: `test_buffered_io_main: all 3 tests passed`

- [ ] **Step 9: Commit**

```bash
git add cpp-common/lucene/store/BufferedIndexInput.{hpp,cpp} \
        cpp-common/lucene/store/BufferedIndexOutput.{hpp,cpp} \
        cpp-common/lucene/test_buffered_io_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: BufferedIndexInput + BufferedIndexOutput (Phase 1 Task 4)"
```

---

## Task 5: CRC32 + `BufferedChecksum` + `ChecksumIndexInput` + `BufferedChecksumIndexInput`

**Files:**
- Create: `cpp-common/lucene/store/BufferedChecksum.{hpp,cpp}`
- Create: `cpp-common/lucene/store/ChecksumIndexInput.hpp`
- Create: `cpp-common/lucene/store/BufferedChecksumIndexInput.{hpp,cpp}`
- Create: `cpp-common/lucene/test_checksum_io_main.cpp`
- Modify: `cpp-common/lucene/store/BufferedIndexOutput.cpp` (wire `crc` into `writeByte`/`writeBytes`)

**Reference Java:** `upstream/.../store/BufferedChecksum.java`, `ChecksumIndexInput.java`, `BufferedChecksumIndexInput.java`. Lucene uses `java.util.zip.CRC32`. Use zlib's `crc32_z` for byte-exact match with Java's CRC32 (both are the same polynomial 0xEDB88320, IEEE 802.3).

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_checksum_io_main.cpp`:

```cpp
#include "store/BufferedChecksum.hpp"
#include "store/BufferedChecksumIndexInput.hpp"
#include "store/BufferedIndexOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace lucene::store;

static void test_crc32_empty() {
  BufferedChecksum c;
  assert(c.getValue() == 0);  // zlib CRC32 of empty input is 0
}

static void test_crc32_known_vector() {
  // CRC32("123456789") = 0xCBF43926 per standard test vector
  BufferedChecksum c;
  const char* s = "123456789";
  c.update(reinterpret_cast<const uint8_t*>(s), 9);
  assert(c.getValue() == 0xCBF43926UL);
}

static void test_crc32_incremental() {
  BufferedChecksum a;
  BufferedChecksum b;
  const uint8_t data[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  a.update(data, sizeof(data));
  for (uint8_t byte : data) b.update(byte);
  assert(a.getValue() == b.getValue());
}

class VectorOutput : public BufferedIndexOutput {
 public:
  std::vector<uint8_t> sink;
  explicit VectorOutput(std::string name) : BufferedIndexOutput(name, name) {}
  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    if (static_cast<int64_t>(sink.size()) < pos + static_cast<int64_t>(len)) {
      sink.resize(pos + len);
    }
    std::memcpy(sink.data() + pos, buf, len);
  }
  void close() override { flush(); }
};

static void test_output_checksum_matches() {
  // Writing "123456789" through BufferedIndexOutput should produce CRC 0xCBF43926.
  VectorOutput out("test");
  const char* s = "123456789";
  out.writeBytes(reinterpret_cast<const uint8_t*>(s), 9);
  out.close();
  assert(out.getChecksum() == static_cast<int64_t>(0xCBF43926UL));
}

int main() {
  test_crc32_empty();
  test_crc32_known_vector();
  test_crc32_incremental();
  test_output_checksum_matches();
  std::printf("test_checksum_io_main: all 4 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd build && cmake .. && make test_checksum_io_main 2>&1 | tail -10
```

Expected: compile failure — `BufferedChecksum.hpp` missing.

- [ ] **Step 3: Write `BufferedChecksum.hpp`**

Write to `cpp-common/lucene/store/BufferedChecksum.hpp`:

```cpp
#pragma once

#include <cstddef>
#include <cstdint>

namespace lucene::store {

// Matches Java's java.util.zip.CRC32 byte-for-byte.
// Wraps zlib's crc32_z — same polynomial (0xEDB88320, IEEE 802.3).
class BufferedChecksum {
 public:
  BufferedChecksum();

  void update(uint8_t b);
  void update(const uint8_t* buf, size_t len);
  uint32_t getValue() const;
  void reset();

 private:
  uint32_t value_;  // zlib CRC32 state
};

}  // namespace lucene::store
```

- [ ] **Step 4: Write `BufferedChecksum.cpp`**

Write to `cpp-common/lucene/store/BufferedChecksum.cpp`:

```cpp
#include "BufferedChecksum.hpp"

#include <zlib.h>

namespace lucene::store {

BufferedChecksum::BufferedChecksum() : value_(0) {}

void BufferedChecksum::update(uint8_t b) {
  value_ = static_cast<uint32_t>(::crc32_z(value_, &b, 1));
}

void BufferedChecksum::update(const uint8_t* buf, size_t len) {
  value_ = static_cast<uint32_t>(::crc32_z(value_, buf, len));
}

uint32_t BufferedChecksum::getValue() const { return value_; }

void BufferedChecksum::reset() { value_ = 0; }

}  // namespace lucene::store
```

- [ ] **Step 5: Wire CRC into `BufferedIndexOutput`**

Edit `cpp-common/lucene/store/BufferedIndexOutput.hpp`. Replace `uint32_t crc = 0;` with:

```cpp
  BufferedChecksum checksum_;
```

And add include: `#include "BufferedChecksum.hpp"` at the top.

Edit `cpp-common/lucene/store/BufferedIndexOutput.cpp`. Replace the `writeByte` body:

```cpp
void BufferedIndexOutput::writeByte(uint8_t b) {
  if (bufferPos >= buffer.size()) flush();
  buffer[bufferPos++] = b;
  filePos++;
  checksum_.update(b);
}
```

Replace the `writeBytes` body to call `checksum_.update(src, len)`:

```cpp
void BufferedIndexOutput::writeBytes(const uint8_t* src, size_t len) {
  checksum_.update(src, len);
  if (bufferPos + len > buffer.size()) {
    flush();
    if (len >= buffer.size()) {
      writeInternal(filePos, src, len);
      filePos += len;
      return;
    }
  }
  std::memcpy(buffer.data() + bufferPos, src, len);
  bufferPos += len;
  filePos += len;
}
```

Replace `getChecksum`:

```cpp
int64_t BufferedIndexOutput::getChecksum() const {
  return static_cast<int64_t>(checksum_.getValue());
}
```

- [ ] **Step 6: Write `ChecksumIndexInput.hpp`**

Write to `cpp-common/lucene/store/ChecksumIndexInput.hpp`:

```cpp
#pragma once

#include "IndexInput.hpp"

namespace lucene::store {

class ChecksumIndexInput : public IndexInput {
 public:
  using IndexInput::IndexInput;

  virtual int64_t getChecksum() const = 0;

  // Lucene disallows seek backward on ChecksumIndexInput (would invalidate checksum).
  // Forward seek is allowed — it reads-and-discards to keep checksum current.
  void seek(int64_t pos) override;
};

}  // namespace lucene::store
```

Write trivial `ChecksumIndexInput.cpp`:

```cpp
#include "ChecksumIndexInput.hpp"

namespace lucene::store {

void ChecksumIndexInput::seek(int64_t pos) {
  int64_t curFP = getFilePointer();
  if (pos < curFP) {
    throw IOException("ChecksumIndexInput cannot seek backward");
  }
  skipBytes(static_cast<size_t>(pos - curFP));
}

}  // namespace lucene::store
```

- [ ] **Step 7: Write `BufferedChecksumIndexInput.hpp`**

Write to `cpp-common/lucene/store/BufferedChecksumIndexInput.hpp`:

```cpp
#pragma once

#include <memory>

#include "BufferedChecksum.hpp"
#include "ChecksumIndexInput.hpp"

namespace lucene::store {

class BufferedChecksumIndexInput : public ChecksumIndexInput {
 public:
  explicit BufferedChecksumIndexInput(std::shared_ptr<IndexInput> main);

  uint8_t readByte() override;
  void readBytes(uint8_t* dst, size_t len) override;
  int64_t getFilePointer() const override;
  int64_t length() const override;
  int64_t getChecksum() const override;

  std::shared_ptr<DataInput> clone() const override;
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw UnsupportedOperationException(
        "BufferedChecksumIndexInput.slice not supported");
  }
  void close() override;

 private:
  std::shared_ptr<IndexInput> main_;
  BufferedChecksum checksum_;
};

}  // namespace lucene::store
```

- [ ] **Step 8: Write `BufferedChecksumIndexInput.cpp`**

Write to `cpp-common/lucene/store/BufferedChecksumIndexInput.cpp`:

```cpp
#include "BufferedChecksumIndexInput.hpp"

namespace lucene::store {

BufferedChecksumIndexInput::BufferedChecksumIndexInput(std::shared_ptr<IndexInput> main)
    : ChecksumIndexInput(main->getName()), main_(std::move(main)) {}

uint8_t BufferedChecksumIndexInput::readByte() {
  uint8_t b = main_->readByte();
  checksum_.update(b);
  return b;
}

void BufferedChecksumIndexInput::readBytes(uint8_t* dst, size_t len) {
  main_->readBytes(dst, len);
  checksum_.update(dst, len);
}

int64_t BufferedChecksumIndexInput::getFilePointer() const {
  return main_->getFilePointer();
}

int64_t BufferedChecksumIndexInput::length() const { return main_->length(); }

int64_t BufferedChecksumIndexInput::getChecksum() const {
  return static_cast<int64_t>(checksum_.getValue());
}

std::shared_ptr<DataInput> BufferedChecksumIndexInput::clone() const {
  // ChecksumIndexInput's clone is generally not allowed (would duplicate checksum state
  // incoherently). Lucene's BufferedChecksumIndexInput.clone() throws.
  throw UnsupportedOperationException(
      "BufferedChecksumIndexInput.clone not supported");
}

void BufferedChecksumIndexInput::close() { main_->close(); }

}  // namespace lucene::store
```

- [ ] **Step 9: Add to CMakeLists.txt**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/BufferedChecksum.cpp
  store/ChecksumIndexInput.cpp
  store/BufferedChecksumIndexInput.cpp
)
target_link_libraries(cpp_common_lucene PUBLIC ZLIB::ZLIB)

add_executable(test_checksum_io_main test_checksum_io_main.cpp)
target_link_libraries(test_checksum_io_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.checksum_io COMMAND test_checksum_io_main)
```

- [ ] **Step 10: Build + run test**

```bash
cd build && cmake .. && make test_checksum_io_main -j4 && ./cpp-common/lucene/test_checksum_io_main
```

Expected: `test_checksum_io_main: all 4 tests passed`

- [ ] **Step 11: Commit**

```bash
git add cpp-common/lucene/store/BufferedChecksum.{hpp,cpp} \
        cpp-common/lucene/store/ChecksumIndexInput.{hpp,cpp} \
        cpp-common/lucene/store/BufferedChecksumIndexInput.{hpp,cpp} \
        cpp-common/lucene/store/BufferedIndexOutput.{hpp,cpp} \
        cpp-common/lucene/test_checksum_io_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: CRC32 + ChecksumIndexInput (Phase 1 Task 5)"
```

---

## Task 6: `Lock` + `NoLockFactory`

**Files:**
- Create: `cpp-common/lucene/store/Lock.hpp`
- Create: `cpp-common/lucene/store/LockFactory.hpp`
- Create: `cpp-common/lucene/store/NoLockFactory.{hpp,cpp}`

**Reference Java:** `upstream/.../store/Lock.java`, `LockFactory.java`, `NoLockFactory.java`. `Lock` is an abstract with `ensureValid()` and `close()`. `NoLockFactory` returns a no-op lock — appropriate for DaCapo's single-threaded, single-writer workload.

- [ ] **Step 1: Write `Lock.hpp`**

Write to `cpp-common/lucene/store/Lock.hpp`:

```cpp
#pragma once

namespace lucene::store {

class Lock {
 public:
  virtual ~Lock() = default;
  virtual void ensureValid() = 0;
  virtual void close() = 0;
};

}  // namespace lucene::store
```

- [ ] **Step 2: Write `LockFactory.hpp`**

Write to `cpp-common/lucene/store/LockFactory.hpp`:

```cpp
#pragma once

#include <memory>
#include <string>

namespace lucene::store {

class Directory;
class Lock;

class LockFactory {
 public:
  virtual ~LockFactory() = default;
  virtual std::shared_ptr<Lock> obtainLock(Directory& dir, const std::string& lockName) = 0;
};

}  // namespace lucene::store
```

- [ ] **Step 3: Write `NoLockFactory.hpp`**

Write to `cpp-common/lucene/store/NoLockFactory.hpp`:

```cpp
#pragma once

#include "LockFactory.hpp"

namespace lucene::store {

class NoLockFactory : public LockFactory {
 public:
  std::shared_ptr<Lock> obtainLock(Directory& dir, const std::string& lockName) override;
  static NoLockFactory& INSTANCE();
};

}  // namespace lucene::store
```

- [ ] **Step 4: Write `NoLockFactory.cpp`**

Write to `cpp-common/lucene/store/NoLockFactory.cpp`:

```cpp
#include "NoLockFactory.hpp"

#include "Lock.hpp"

namespace lucene::store {

namespace {
class NoLock : public Lock {
 public:
  void ensureValid() override {}
  void close() override {}
};
}  // namespace

std::shared_ptr<Lock> NoLockFactory::obtainLock(Directory&, const std::string&) {
  return std::make_shared<NoLock>();
}

NoLockFactory& NoLockFactory::INSTANCE() {
  static NoLockFactory inst;
  return inst;
}

}  // namespace lucene::store
```

- [ ] **Step 5: Add to CMakeLists.txt**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/NoLockFactory.cpp
)
```

- [ ] **Step 6: Build**

```bash
cd build && cmake .. && make cpp_common_lucene -j4 2>&1 | tail -5
```

Expected: clean build. No test — exercised by `Directory` in Task 7.

- [ ] **Step 7: Commit**

```bash
git add cpp-common/lucene/store/Lock.hpp \
        cpp-common/lucene/store/LockFactory.hpp \
        cpp-common/lucene/store/NoLockFactory.{hpp,cpp} \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: Lock + NoLockFactory (Phase 1 Task 6)"
```

---

## Task 7: `Directory` abstract + `BaseDirectory`

**Files:**
- Create: `cpp-common/lucene/store/Directory.{hpp,cpp}`
- Create: `cpp-common/lucene/store/BaseDirectory.{hpp,cpp}`

**Reference Java:** `upstream/.../store/Directory.java`, `BaseDirectory.java`. `Directory` is abstract with: `listAll`, `deleteFile`, `fileLength`, `createOutput`, `createTempOutput`, `sync`, `syncMetaData`, `rename`, `openInput`, `obtainLock`, `close`. `BaseDirectory` adds a `LockFactory` field and routes `obtainLock` to it.

- [ ] **Step 1: Write `Directory.hpp`**

Write to `cpp-common/lucene/store/Directory.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace lucene::store {

class IOContext;
class IndexInput;
class IndexOutput;
class Lock;

class Directory {
 public:
  virtual ~Directory() = default;

  virtual std::vector<std::string> listAll() = 0;
  virtual void deleteFile(const std::string& name) = 0;
  virtual int64_t fileLength(const std::string& name) = 0;

  virtual std::shared_ptr<IndexOutput> createOutput(const std::string& name,
                                                    const IOContext& ctx) = 0;
  virtual std::shared_ptr<IndexOutput> createTempOutput(const std::string& prefix,
                                                        const std::string& suffix,
                                                        const IOContext& ctx) = 0;

  virtual void sync(const std::set<std::string>& names) = 0;
  virtual void syncMetaData() = 0;
  virtual void rename(const std::string& source, const std::string& dest) = 0;

  virtual std::shared_ptr<IndexInput> openInput(const std::string& name,
                                                 const IOContext& ctx) = 0;

  virtual std::shared_ptr<Lock> obtainLock(const std::string& name) = 0;

  virtual void close() = 0;
};

}  // namespace lucene::store
```

`Directory.cpp` is trivial (empty namespace block to host the vtable):

```cpp
#include "Directory.hpp"
```

- [ ] **Step 2: Write `BaseDirectory.hpp`**

Write to `cpp-common/lucene/store/BaseDirectory.hpp`:

```cpp
#pragma once

#include <memory>
#include <string>

#include "Directory.hpp"
#include "LockFactory.hpp"

namespace lucene::store {

class BaseDirectory : public Directory {
 public:
  explicit BaseDirectory(std::shared_ptr<LockFactory> lockFactory);
  std::shared_ptr<Lock> obtainLock(const std::string& name) override;

 protected:
  const std::shared_ptr<LockFactory> lockFactory_;
  bool isOpen_ = true;

  void ensureOpen() const;
};

}  // namespace lucene::store
```

- [ ] **Step 3: Write `BaseDirectory.cpp`**

Write to `cpp-common/lucene/store/BaseDirectory.cpp`:

```cpp
#include "BaseDirectory.hpp"

#include "../AlreadyClosedException.hpp"
#include "Lock.hpp"

namespace lucene::store {

BaseDirectory::BaseDirectory(std::shared_ptr<LockFactory> lockFactory)
    : lockFactory_(std::move(lockFactory)) {}

std::shared_ptr<Lock> BaseDirectory::obtainLock(const std::string& name) {
  ensureOpen();
  return lockFactory_->obtainLock(*this, name);
}

void BaseDirectory::ensureOpen() const {
  if (!isOpen_) throw AlreadyClosedException("this Directory is closed");
}

}  // namespace lucene::store
```

- [ ] **Step 4: Add to CMakeLists.txt**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/Directory.cpp
  store/BaseDirectory.cpp
)
```

- [ ] **Step 5: Build**

```bash
cd build && cmake .. && make cpp_common_lucene -j4 2>&1 | tail -5
```

Expected: clean. No test — exercised via `NIOFSDirectory` in Task 8.

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/store/Directory.{hpp,cpp} \
        cpp-common/lucene/store/BaseDirectory.{hpp,cpp} \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: Directory + BaseDirectory (Phase 1 Task 7)"
```

---

## Task 8: `FSDirectory` + `NIOFSDirectory` + `test_fs_directory_main`

**Files:**
- Create: `cpp-common/lucene/store/FSDirectory.{hpp,cpp}`
- Create: `cpp-common/lucene/store/NIOFSDirectory.{hpp,cpp}`
- Create: `cpp-common/lucene/test_fs_directory_main.cpp`

**Reference Java:** `upstream/.../store/FSDirectory.java`, `NIOFSDirectory.java`, plus Java's temp-output naming for `createTempOutput`. `NIOFSDirectory` uses `FileChannel.read(ByteBuffer, long)` — C++ equivalent is POSIX `pread`. Writes go through a `BufferedIndexOutput` subclass that calls `pwrite`.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_fs_directory_main.cpp`:

```cpp
#include "store/IOContext.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IndexInput.hpp"
#include "store/IndexOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace lucene::store;

static fs::path make_scratch_dir() {
  fs::path base = fs::temp_directory_path() / "test_fs_directory_main";
  fs::remove_all(base);
  fs::create_directories(base);
  return base;
}

static void test_write_read_roundtrip() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  {
    auto out = dir->createOutput("hello.dat", IOContext::DEFAULT_CTX());
    for (int i = 0; i < 1000; i++) out->writeInt(i);
    out->close();
  }

  {
    auto in = dir->openInput("hello.dat", IOContext::DEFAULT_CTX());
    assert(in->length() == 4000);
    for (int i = 0; i < 1000; i++) assert(in->readInt() == i);
    in->close();
  }

  dir->close();
  fs::remove_all(path);
}

static void test_list_files() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  for (const char* n : {"a.dat", "b.dat", "c.dat"}) {
    auto out = dir->createOutput(n, IOContext::DEFAULT_CTX());
    out->writeByte(0x42);
    out->close();
  }

  auto files = dir->listAll();
  std::set<std::string> got(files.begin(), files.end());
  assert(got == std::set<std::string>({"a.dat", "b.dat", "c.dat"}));

  dir->close();
  fs::remove_all(path);
}

static void test_file_length_and_delete() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  auto out = dir->createOutput("x.dat", IOContext::DEFAULT_CTX());
  for (int i = 0; i < 100; i++) out->writeByte(0xAB);
  out->close();

  assert(dir->fileLength("x.dat") == 100);
  dir->deleteFile("x.dat");

  auto files = dir->listAll();
  for (const auto& f : files) assert(f != "x.dat");

  dir->close();
  fs::remove_all(path);
}

static void test_rename() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  auto out = dir->createOutput("old.dat", IOContext::DEFAULT_CTX());
  out->writeInt(0xDEADBEEF);
  out->close();

  dir->rename("old.dat", "new.dat");

  auto in = dir->openInput("new.dat", IOContext::DEFAULT_CTX());
  assert(in->readInt() == static_cast<int32_t>(0xDEADBEEF));
  in->close();

  dir->close();
  fs::remove_all(path);
}

int main() {
  test_write_read_roundtrip();
  test_list_files();
  test_file_length_and_delete();
  test_rename();
  std::printf("test_fs_directory_main: all 4 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd build && cmake .. && make test_fs_directory_main 2>&1 | tail -10
```

Expected: compile failure — `NIOFSDirectory.hpp` missing.

- [ ] **Step 3: Write `FSDirectory.hpp`**

Write to `cpp-common/lucene/store/FSDirectory.hpp`:

```cpp
#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "BaseDirectory.hpp"

namespace lucene::store {

class FSDirectory : public BaseDirectory {
 public:
  FSDirectory(std::string path, std::shared_ptr<LockFactory> lockFactory);

  std::vector<std::string> listAll() override;
  void deleteFile(const std::string& name) override;
  int64_t fileLength(const std::string& name) override;

  std::shared_ptr<IndexOutput> createOutput(const std::string& name,
                                             const IOContext& ctx) override;
  std::shared_ptr<IndexOutput> createTempOutput(const std::string& prefix,
                                                 const std::string& suffix,
                                                 const IOContext& ctx) override;

  void sync(const std::set<std::string>& names) override;
  void syncMetaData() override;
  void rename(const std::string& source, const std::string& dest) override;

  void close() override;

  const std::filesystem::path& getDirectory() const { return path_; }

 protected:
  const std::filesystem::path path_;
  uint64_t nextTempCounter_ = 0;

  // Shared FSIndexOutput helper is an inner class in Java — we implement as
  // a file-scope class in FSDirectory.cpp (Task 8 Step 5).
};

}  // namespace lucene::store
```

- [ ] **Step 4: Write `FSDirectory.cpp`**

Write to `cpp-common/lucene/store/FSDirectory.cpp`:

```cpp
#include "FSDirectory.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <memory>
#include <system_error>

#include "../IOException.hpp"
#include "BufferedIndexOutput.hpp"
#include "IOContext.hpp"
#include "NoLockFactory.hpp"

namespace lucene::store {

namespace {

// FSIndexOutput — BufferedIndexOutput subclass that writes through pwrite.
class FSIndexOutput : public BufferedIndexOutput {
 public:
  FSIndexOutput(const std::filesystem::path& path, const std::string& name)
      : BufferedIndexOutput(path.string(), name) {
    fd_ = ::open(path.string().c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd_ < 0) throw IOException("open(" + path.string() + ") failed: " +
                                    std::strerror(errno));
  }

  ~FSIndexOutput() override {
    if (fd_ >= 0) {
      // Safety net — destructor should not throw.
      ::close(fd_);
      fd_ = -1;
    }
  }

  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    size_t written = 0;
    while (written < len) {
      ssize_t n = ::pwrite(fd_, buf + written, len - written,
                           pos + static_cast<off_t>(written));
      if (n < 0) {
        if (errno == EINTR) continue;
        throw IOException(std::string("pwrite failed: ") + std::strerror(errno));
      }
      if (n == 0) throw IOException("pwrite returned 0");
      written += static_cast<size_t>(n);
    }
  }

  void close() override {
    if (fd_ < 0) return;
    flush();
    if (::close(fd_) != 0) {
      throw IOException(std::string("close failed: ") + std::strerror(errno));
    }
    fd_ = -1;
  }

 private:
  int fd_ = -1;
};

}  // namespace

FSDirectory::FSDirectory(std::string path, std::shared_ptr<LockFactory> lockFactory)
    : BaseDirectory(std::move(lockFactory)), path_(std::move(path)) {
  std::error_code ec;
  std::filesystem::create_directories(path_, ec);
  if (ec) throw IOException("create_directories failed: " + ec.message());
}

std::vector<std::string> FSDirectory::listAll() {
  ensureOpen();
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(path_, ec)) {
    if (!entry.is_regular_file()) continue;
    out.push_back(entry.path().filename().string());
  }
  if (ec) throw IOException("listAll failed: " + ec.message());
  std::sort(out.begin(), out.end());  // Lucene requires sorted output
  return out;
}

void FSDirectory::deleteFile(const std::string& name) {
  ensureOpen();
  std::error_code ec;
  std::filesystem::remove(path_ / name, ec);
  if (ec) throw IOException("remove failed: " + ec.message());
}

int64_t FSDirectory::fileLength(const std::string& name) {
  ensureOpen();
  std::error_code ec;
  auto sz = std::filesystem::file_size(path_ / name, ec);
  if (ec) throw IOException("file_size failed: " + ec.message());
  return static_cast<int64_t>(sz);
}

std::shared_ptr<IndexOutput> FSDirectory::createOutput(const std::string& name,
                                                        const IOContext& /*ctx*/) {
  ensureOpen();
  return std::make_shared<FSIndexOutput>(path_ / name, name);
}

std::shared_ptr<IndexOutput> FSDirectory::createTempOutput(const std::string& prefix,
                                                            const std::string& suffix,
                                                            const IOContext& ctx) {
  ensureOpen();
  for (;;) {
    std::string name = prefix + "_" + std::to_string(nextTempCounter_++) + "_" + suffix +
                       ".tmp";
    auto full = path_ / name;
    if (!std::filesystem::exists(full)) {
      return std::make_shared<FSIndexOutput>(full, name);
    }
  }
}

void FSDirectory::sync(const std::set<std::string>& names) {
  ensureOpen();
  for (const auto& name : names) {
    auto full = path_ / name;
    int fd = ::open(full.string().c_str(), O_RDONLY);
    if (fd < 0) throw IOException("sync open failed: " + std::strerror(errno));
    if (::fsync(fd) != 0) {
      ::close(fd);
      throw IOException("sync fsync failed: " + std::strerror(errno));
    }
    ::close(fd);
  }
}

void FSDirectory::syncMetaData() {
  ensureOpen();
  int fd = ::open(path_.string().c_str(), O_RDONLY);
  if (fd < 0) return;  // some filesystems reject O_RDONLY on dirs — not fatal
  ::fsync(fd);
  ::close(fd);
}

void FSDirectory::rename(const std::string& source, const std::string& dest) {
  ensureOpen();
  std::error_code ec;
  std::filesystem::rename(path_ / source, path_ / dest, ec);
  if (ec) throw IOException("rename failed: " + ec.message());
}

void FSDirectory::close() { isOpen_ = false; }

}  // namespace lucene::store
```

- [ ] **Step 5: Write `NIOFSDirectory.hpp`**

Write to `cpp-common/lucene/store/NIOFSDirectory.hpp`:

```cpp
#pragma once

#include "FSDirectory.hpp"

namespace lucene::store {

class NIOFSDirectory : public FSDirectory {
 public:
  explicit NIOFSDirectory(std::string path,
                          std::shared_ptr<LockFactory> lockFactory = nullptr);
  std::shared_ptr<IndexInput> openInput(const std::string& name,
                                         const IOContext& ctx) override;
};

}  // namespace lucene::store
```

- [ ] **Step 6: Write `NIOFSDirectory.cpp`**

Write to `cpp-common/lucene/store/NIOFSDirectory.cpp`:

```cpp
#include "NIOFSDirectory.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <memory>
#include <mutex>

#include "../IOException.hpp"
#include "BufferedIndexInput.hpp"
#include "IOContext.hpp"
#include "NoLockFactory.hpp"

namespace lucene::store {

namespace {

// Shared descriptor — multiple clones of the same input share the fd.
// Lucene's NIOFSIndexInput does the same with FileChannel.
struct SharedFD {
  int fd;
  int64_t length;
  explicit SharedFD(const std::filesystem::path& p) {
    fd = ::open(p.string().c_str(), O_RDONLY);
    if (fd < 0) {
      throw IOException("open(" + p.string() + ") failed: " + std::strerror(errno));
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0) {
      ::close(fd);
      throw IOException(std::string("fstat failed: ") + std::strerror(errno));
    }
    length = static_cast<int64_t>(st.st_size);
  }
  ~SharedFD() { if (fd >= 0) ::close(fd); }
  SharedFD(const SharedFD&) = delete;
  SharedFD& operator=(const SharedFD&) = delete;
};

class NIOFSIndexInput : public BufferedIndexInput {
 public:
  NIOFSIndexInput(std::shared_ptr<SharedFD> sfd, const std::string& name,
                  int64_t off, int64_t len)
      : BufferedIndexInput(name), sfd_(std::move(sfd)), offset_(off), length_(len) {}

  int64_t length() const override { return length_; }

  void readInternal(int64_t pos, uint8_t* buf, size_t len) override {
    size_t done = 0;
    while (done < len) {
      ssize_t n = ::pread(sfd_->fd, buf + done, len - done,
                          offset_ + pos + static_cast<off_t>(done));
      if (n < 0) {
        if (errno == EINTR) continue;
        throw IOException(std::string("pread failed: ") + std::strerror(errno));
      }
      if (n == 0) throw EOFException("NIOFSIndexInput EOF");
      done += static_cast<size_t>(n);
    }
  }

  std::shared_ptr<IndexInput> slice(const std::string& sliceDesc, int64_t off,
                                     int64_t len) override {
    if (off < 0 || len < 0 || off + len > length_) {
      throw IllegalArgumentException("slice out of range");
    }
    return std::make_shared<NIOFSIndexInput>(sfd_, sliceDesc, offset_ + off, len);
  }

  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<NIOFSIndexInput>(sfd_, resourceDescription, offset_, length_);
    c->seek(const_cast<NIOFSIndexInput*>(this)->getFilePointer());
    return c;
  }

  void close() override { sfd_.reset(); }

 private:
  std::shared_ptr<SharedFD> sfd_;
  int64_t offset_;
  int64_t length_;
};

}  // namespace

NIOFSDirectory::NIOFSDirectory(std::string path, std::shared_ptr<LockFactory> lockFactory)
    : FSDirectory(std::move(path),
                  lockFactory ? lockFactory
                              : std::shared_ptr<LockFactory>(&NoLockFactory::INSTANCE(),
                                                              [](LockFactory*) {})) {}

std::shared_ptr<IndexInput> NIOFSDirectory::openInput(const std::string& name,
                                                       const IOContext& /*ctx*/) {
  ensureOpen();
  auto full = path_ / name;
  auto sfd = std::make_shared<SharedFD>(full);
  return std::make_shared<NIOFSIndexInput>(sfd, name, 0, sfd->length);
}

}  // namespace lucene::store
```

- [ ] **Step 7: Add to CMakeLists.txt**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  store/FSDirectory.cpp
  store/NIOFSDirectory.cpp
)

add_executable(test_fs_directory_main test_fs_directory_main.cpp)
target_link_libraries(test_fs_directory_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.fs_directory COMMAND test_fs_directory_main)
```

- [ ] **Step 8: Build + run**

```bash
cd build && cmake .. && make test_fs_directory_main -j4 && ./cpp-common/lucene/test_fs_directory_main
```

Expected: `test_fs_directory_main: all 4 tests passed`

- [ ] **Step 9: Commit**

```bash
git add cpp-common/lucene/store/FSDirectory.{hpp,cpp} \
        cpp-common/lucene/store/NIOFSDirectory.{hpp,cpp} \
        cpp-common/lucene/test_fs_directory_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/store: FSDirectory + NIOFSDirectory (Phase 1 Task 8)"
```

---

## Task 9: `ArrayUtil`

**Files:**
- Create: `cpp-common/lucene/util/ArrayUtil.{hpp,cpp}`
- Create: `cpp-common/lucene/test_array_util_main.cpp`

**Reference Java:** `upstream/.../util/ArrayUtil.java`. Port the growth helpers used by the Phase 1 consumers (`ByteBlockPool`, `IntBlockPool`, `BytesRefHash`): `oversize(minTargetSize, bytesPerElement)`, `grow(byte[], minSize)`, `grow(int[], minSize)`, `growExact`. Skip the sort helpers (not on Phase 1's hot path).

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_array_util_main.cpp`:

```cpp
#include "util/ArrayUtil.hpp"
#include <cassert>
#include <cstdio>

using namespace lucene::util;

static void test_oversize_growth() {
  // Lucene's oversize(min, bytesPerElement) returns ≥ min, rounded up per policy:
  //   newSize = min + min/8 + 3, then round to alignment based on bytesPerElement.
  assert(ArrayUtil::oversize(0, 4) == 0);
  assert(ArrayUtil::oversize(1, 4) >= 1);
  assert(ArrayUtil::oversize(100, 4) >= 100);
  // Monotonically non-decreasing:
  int prev = 0;
  for (int i = 0; i < 1000; i++) {
    int n = ArrayUtil::oversize(i, 4);
    assert(n >= i);
    assert(n >= prev);
    prev = n;
  }
}

static void test_grow_byte_array() {
  std::vector<uint8_t> v{1, 2, 3};
  auto bigger = ArrayUtil::grow(v, 10);
  assert(bigger.size() >= 10);
  assert(bigger[0] == 1 && bigger[1] == 2 && bigger[2] == 3);
}

static void test_grow_int_array() {
  std::vector<int32_t> v{10, 20, 30};
  auto bigger = ArrayUtil::grow(v, 8);
  assert(bigger.size() >= 8);
  assert(bigger[0] == 10 && bigger[1] == 20 && bigger[2] == 30);
}

int main() {
  test_oversize_growth();
  test_grow_byte_array();
  test_grow_int_array();
  std::printf("test_array_util_main: all 3 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd build && cmake .. && make test_array_util_main 2>&1 | tail -10
```

Expected: compile failure — `ArrayUtil.hpp` missing.

- [ ] **Step 3: Write `ArrayUtil.hpp`**

Write to `cpp-common/lucene/util/ArrayUtil.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <vector>

namespace lucene::util {

class ArrayUtil {
 public:
  // Lucene's exact oversize formula from ArrayUtil.java:
  //   extra = minTargetSize >> 3, if extra < 3 then extra = 3;
  //   newSize = minTargetSize + extra;
  //   round up to alignment based on bytesPerElement:
  //     1 byte → align to 8, 2 → 4, 4 → 2, 8+ → 1.
  static int oversize(int minTargetSize, int bytesPerElement);

  // Grow `v` to at least `minSize` elements, preserving prefix contents.
  // Uses oversize(minSize, sizeof(T)) for the new capacity.
  template <class T>
  static std::vector<T> grow(const std::vector<T>& v, int minSize) {
    if (static_cast<int>(v.size()) >= minSize) return v;
    std::vector<T> out(static_cast<size_t>(oversize(minSize, static_cast<int>(sizeof(T)))));
    std::copy(v.begin(), v.end(), out.begin());
    return out;
  }

  // In-place grow (matches Java's `grow(byte[], int)` that returns the new array).
  template <class T>
  static std::vector<T>& grow_inplace(std::vector<T>& v, int minSize) {
    if (static_cast<int>(v.size()) < minSize) {
      v.resize(static_cast<size_t>(oversize(minSize, static_cast<int>(sizeof(T)))));
    }
    return v;
  }
};

}  // namespace lucene::util
```

- [ ] **Step 4: Write `ArrayUtil.cpp`**

Write to `cpp-common/lucene/util/ArrayUtil.cpp`:

```cpp
#include "ArrayUtil.hpp"

namespace lucene::util {

int ArrayUtil::oversize(int minTargetSize, int bytesPerElement) {
  if (minTargetSize < 0) return 0;
  if (minTargetSize == 0) return 0;

  int extra = minTargetSize >> 3;
  if (extra < 3) extra = 3;
  int newSize = minTargetSize + extra;

  // Round up per alignment rules (Java ArrayUtil):
  if (bytesPerElement == 1) {
    return (newSize + 7) & ~7;
  } else if (bytesPerElement == 2) {
    return (newSize + 3) & ~3;
  } else if (bytesPerElement == 4) {
    return (newSize + 1) & ~1;
  } else {
    return newSize;
  }
}

}  // namespace lucene::util
```

- [ ] **Step 5: Add to CMakeLists + build + run**

Append to `cpp-common/lucene/CMakeLists.txt`:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/ArrayUtil.cpp
)
add_executable(test_array_util_main test_array_util_main.cpp)
target_link_libraries(test_array_util_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.array_util COMMAND test_array_util_main)
```

```bash
cd build && cmake .. && make test_array_util_main -j4 && ./cpp-common/lucene/test_array_util_main
```

Expected: `test_array_util_main: all 3 tests passed`

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/util/ArrayUtil.{hpp,cpp} \
        cpp-common/lucene/test_array_util_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util: ArrayUtil (Phase 1 Task 9)"
```

---

## Task 10: `UnicodeUtil`

**Files:**
- Create: `cpp-common/lucene/util/UnicodeUtil.{hpp,cpp}`
- Create: `cpp-common/lucene/test_unicode_util_main.cpp`

**Reference Java:** `upstream/.../util/UnicodeUtil.java`. Port the three methods Phase 1 needs: `UTF8toUTF16(byte[], off, len, char[])`, `UTF16toUTF8(char[], off, len, byte[])`, and `UTF8toUTF32(byte[], off, len, int[])` (only the first two are on the Phase 1 hot path; port UTF32 form in Phase 2 if needed). Lucene's implementation is hand-tuned; match the byte count logic exactly — analyzer UTF-16 internal representation depends on it.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_unicode_util_main.cpp`:

```cpp
#include "util/UnicodeUtil.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace lucene::util;

static void test_ascii_roundtrip() {
  const char* s = "hello world";
  std::vector<uint16_t> utf16(32);
  int n16 = UnicodeUtil::UTF8toUTF16(reinterpret_cast<const uint8_t*>(s), 0, 11,
                                      utf16.data());
  assert(n16 == 11);
  for (int i = 0; i < 11; i++) assert(utf16[i] == static_cast<uint16_t>(s[i]));

  std::vector<uint8_t> utf8(32);
  int n8 = UnicodeUtil::UTF16toUTF8(utf16.data(), 0, 11, utf8.data());
  assert(n8 == 11);
  for (int i = 0; i < 11; i++) assert(utf8[i] == static_cast<uint8_t>(s[i]));
}

static void test_non_ascii_roundtrip() {
  // "λ" (U+03BB): UTF-8 0xCE 0xBB; UTF-16 0x03BB (single unit)
  const uint8_t utf8_in[] = {0xCE, 0xBB};
  uint16_t utf16[4] = {};
  int n16 = UnicodeUtil::UTF8toUTF16(utf8_in, 0, 2, utf16);
  assert(n16 == 1);
  assert(utf16[0] == 0x03BB);

  uint8_t utf8_out[8] = {};
  int n8 = UnicodeUtil::UTF16toUTF8(utf16, 0, 1, utf8_out);
  assert(n8 == 2);
  assert(utf8_out[0] == 0xCE && utf8_out[1] == 0xBB);
}

static void test_surrogate_pair() {
  // U+1F600 😀: UTF-8 F0 9F 98 80; UTF-16 surrogate pair D83D DE00
  const uint8_t utf8_in[] = {0xF0, 0x9F, 0x98, 0x80};
  uint16_t utf16[4] = {};
  int n16 = UnicodeUtil::UTF8toUTF16(utf8_in, 0, 4, utf16);
  assert(n16 == 2);
  assert(utf16[0] == 0xD83D);
  assert(utf16[1] == 0xDE00);

  uint8_t utf8_out[8] = {};
  int n8 = UnicodeUtil::UTF16toUTF8(utf16, 0, 2, utf8_out);
  assert(n8 == 4);
  for (int i = 0; i < 4; i++) assert(utf8_out[i] == utf8_in[i]);
}

int main() {
  test_ascii_roundtrip();
  test_non_ascii_roundtrip();
  test_surrogate_pair();
  std::printf("test_unicode_util_main: all 3 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Run test to verify failure**

```bash
cd build && cmake .. && make test_unicode_util_main 2>&1 | tail -10
```

Expected: compile failure.

- [ ] **Step 3: Write `UnicodeUtil.hpp`**

Write to `cpp-common/lucene/util/UnicodeUtil.hpp`:

```cpp
#pragma once

#include <cstddef>
#include <cstdint>

namespace lucene::util {

class UnicodeUtil {
 public:
  static constexpr int UNI_SUR_HIGH_START = 0xD800;
  static constexpr int UNI_SUR_HIGH_END = 0xDBFF;
  static constexpr int UNI_SUR_LOW_START = 0xDC00;
  static constexpr int UNI_SUR_LOW_END = 0xDFFF;

  // Decode UTF-8 bytes [utf8+offset, utf8+offset+length) into utf16 output.
  // utf16 must be large enough: at most `length` code units.
  // Returns number of UTF-16 code units written.
  static int UTF8toUTF16(const uint8_t* utf8, int offset, int length, uint16_t* utf16);

  // Encode UTF-16 code units [utf16+offset, utf16+offset+length) into utf8 bytes.
  // utf8 must be large enough: at most `length * 3` bytes for BMP;
  //   `length * 4 / 2` for surrogate pairs — so `length * 4` is always safe.
  // Returns number of UTF-8 bytes written.
  static int UTF16toUTF8(const uint16_t* utf16, int offset, int length, uint8_t* utf8);
};

}  // namespace lucene::util
```

- [ ] **Step 4: Write `UnicodeUtil.cpp`**

Write to `cpp-common/lucene/util/UnicodeUtil.cpp`. The implementation transliterates Lucene's `UnicodeUtil.UTF8toUTF16` and `UTF16toUTF8`; read `upstream/.../util/UnicodeUtil.java` before writing:

```cpp
#include "UnicodeUtil.hpp"

namespace lucene::util {

int UnicodeUtil::UTF8toUTF16(const uint8_t* utf8, int offset, int length, uint16_t* utf16) {
  int out = 0;
  int end = offset + length;
  int i = offset;
  while (i < end) {
    uint8_t b = utf8[i++];
    if (b < 0x80) {
      utf16[out++] = b;
    } else if (b < 0xC0) {
      // invalid continuation byte as start — treat as replacement
      utf16[out++] = 0xFFFD;
    } else if (b < 0xE0) {
      uint32_t cp = (static_cast<uint32_t>(b & 0x1F) << 6) |
                    static_cast<uint32_t>(utf8[i++] & 0x3F);
      utf16[out++] = static_cast<uint16_t>(cp);
    } else if (b < 0xF0) {
      uint32_t cp = (static_cast<uint32_t>(b & 0x0F) << 12) |
                    (static_cast<uint32_t>(utf8[i] & 0x3F) << 6) |
                    static_cast<uint32_t>(utf8[i + 1] & 0x3F);
      i += 2;
      utf16[out++] = static_cast<uint16_t>(cp);
    } else {
      uint32_t cp = (static_cast<uint32_t>(b & 0x07) << 18) |
                    (static_cast<uint32_t>(utf8[i] & 0x3F) << 12) |
                    (static_cast<uint32_t>(utf8[i + 1] & 0x3F) << 6) |
                    static_cast<uint32_t>(utf8[i + 2] & 0x3F);
      i += 3;
      cp -= 0x10000;
      utf16[out++] = static_cast<uint16_t>(0xD800 | (cp >> 10));
      utf16[out++] = static_cast<uint16_t>(0xDC00 | (cp & 0x3FF));
    }
  }
  return out;
}

int UnicodeUtil::UTF16toUTF8(const uint16_t* utf16, int offset, int length, uint8_t* utf8) {
  int out = 0;
  int end = offset + length;
  int i = offset;
  while (i < end) {
    uint32_t cp = utf16[i++];
    if (cp >= UNI_SUR_HIGH_START && cp <= UNI_SUR_HIGH_END && i < end) {
      uint32_t low = utf16[i++];
      cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
    }
    if (cp < 0x80) {
      utf8[out++] = static_cast<uint8_t>(cp);
    } else if (cp < 0x800) {
      utf8[out++] = static_cast<uint8_t>(0xC0 | (cp >> 6));
      utf8[out++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      utf8[out++] = static_cast<uint8_t>(0xE0 | (cp >> 12));
      utf8[out++] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
      utf8[out++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    } else {
      utf8[out++] = static_cast<uint8_t>(0xF0 | (cp >> 18));
      utf8[out++] = static_cast<uint8_t>(0x80 | ((cp >> 12) & 0x3F));
      utf8[out++] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
      utf8[out++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    }
  }
  return out;
}

}  // namespace lucene::util
```

- [ ] **Step 5: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/UnicodeUtil.cpp
)
add_executable(test_unicode_util_main test_unicode_util_main.cpp)
target_link_libraries(test_unicode_util_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.unicode_util COMMAND test_unicode_util_main)
```

```bash
cd build && cmake .. && make test_unicode_util_main -j4 && ./cpp-common/lucene/test_unicode_util_main
```

Expected: `test_unicode_util_main: all 3 tests passed`

- [ ] **Step 6: Commit**

```bash
git add cpp-common/lucene/util/UnicodeUtil.{hpp,cpp} \
        cpp-common/lucene/test_unicode_util_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util: UnicodeUtil (Phase 1 Task 10)"
```

---

## Task 11: Extend `BytesRef`

**Files:**
- Modify: `cpp-common/lucene/BytesRef.{hpp,cpp}`

**Reference Java:** `upstream/.../util/BytesRef.java`. The existing header already has the core struct. Add `compareTo(BytesRef)`, `deepCopyOf(BytesRef)` (static), `utf8ToString()`, and `bytesEquals(BytesRef)`.

- [ ] **Step 1: Read current `BytesRef` state**

```bash
cat cpp-common/lucene/BytesRef.hpp
```

Note what methods already exist. The goal of this task is to add only what's missing.

- [ ] **Step 2: Extend `BytesRef.hpp`**

In `cpp-common/lucene/BytesRef.hpp`, add these methods to the existing `BytesRef` class (inside the existing class, not a new class):

```cpp
  // Compares lex-order by unsigned byte, matching Java's BytesRef.compareTo.
  int compareTo(const BytesRef& other) const;

  // Deep copy: returns a new BytesRef whose byte array is independent of `src`.
  static BytesRef deepCopyOf(const BytesRef& src);

  // Interpret the byte range as UTF-8 and return a std::string.
  std::string utf8ToString() const;

  // True iff byte range (length + bytes[offset..offset+length]) is bitwise equal.
  bool bytesEquals(const BytesRef& other) const;
```

- [ ] **Step 3: Extend `BytesRef.cpp`**

Add to `cpp-common/lucene/BytesRef.cpp`:

```cpp
int BytesRef::compareTo(const BytesRef& other) const {
  const uint8_t* a = bytes.data() + offset;
  const uint8_t* b = other.bytes.data() + other.offset;
  int n = std::min(length, other.length);
  for (int i = 0; i < n; i++) {
    int diff = static_cast<int>(a[i]) - static_cast<int>(b[i]);
    if (diff != 0) return diff;
  }
  return length - other.length;
}

BytesRef BytesRef::deepCopyOf(const BytesRef& src) {
  BytesRef out;
  out.bytes.assign(src.bytes.begin() + src.offset,
                   src.bytes.begin() + src.offset + src.length);
  out.offset = 0;
  out.length = src.length;
  return out;
}

std::string BytesRef::utf8ToString() const {
  return std::string(reinterpret_cast<const char*>(bytes.data() + offset),
                     static_cast<size_t>(length));
}

bool BytesRef::bytesEquals(const BytesRef& other) const {
  if (length != other.length) return false;
  return std::memcmp(bytes.data() + offset, other.bytes.data() + other.offset, length) == 0;
}
```

If `BytesRef`'s `bytes` field is already a `std::vector<uint8_t>`, the code above works as-is. If it's `const uint8_t*` + a separate owner, adapt to match. Grep for the field type first: `grep -n 'bytes' cpp-common/lucene/BytesRef.hpp`.

- [ ] **Step 4: Build (no new test — existing `test_bytesref_main.cpp` will be extended in Task 14's BytesRefHash tests)**

```bash
cd build && cmake .. && make cpp_common_lucene -j4 2>&1 | tail -5
```

Expected: clean.

- [ ] **Step 5: Commit**

```bash
git add cpp-common/lucene/BytesRef.{hpp,cpp}
git commit -m "cpp-common/lucene: extend BytesRef with compareTo/deepCopyOf/bytesEquals/utf8ToString (Phase 1 Task 11)"
```

---

## Task 12: `ByteBlockPool`

**Files:**
- Create: `cpp-common/lucene/util/ByteBlockPool.{hpp,cpp}`
- Create: `cpp-common/lucene/test_byte_block_pool_main.cpp`

**Reference Java:** `upstream/.../util/ByteBlockPool.java`. Slab allocator of fixed 32KB byte blocks (`BYTE_BLOCK_SIZE = 1 << 15`). Backs `BytesRefHash` and `TermsHashPerField`. Java uses `Allocator` inner class for the slab recycling — port the minimal `DirectAllocator` subclass (no recycling; each `allocateBuffer` is a fresh `new byte[BYTE_BLOCK_SIZE]`).

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_byte_block_pool_main.cpp`:

```cpp
#include "util/ByteBlockPool.hpp"

#include <cassert>
#include <cstdio>
#include <vector>

using namespace lucene::util;

static void test_single_byte_appends() {
  auto allocator = std::make_shared<ByteBlockPool::DirectAllocator>();
  ByteBlockPool pool(allocator);
  pool.nextBuffer();  // initialize first block

  for (int i = 0; i < 100; i++) pool.append(static_cast<uint8_t>(i));

  for (int i = 0; i < 100; i++) {
    uint8_t got = pool.read(i);
    assert(got == static_cast<uint8_t>(i));
  }
}

static void test_spans_blocks() {
  // BYTE_BLOCK_SIZE = 32768. Write > 32768 bytes and verify each byte reads correctly.
  auto allocator = std::make_shared<ByteBlockPool::DirectAllocator>();
  ByteBlockPool pool(allocator);
  pool.nextBuffer();

  const int N = 40000;  // one full block + a bit
  for (int i = 0; i < N; i++) pool.append(static_cast<uint8_t>(i & 0xFF));
  for (int i = 0; i < N; i++) {
    uint8_t got = pool.read(i);
    assert(got == static_cast<uint8_t>(i & 0xFF));
  }
}

int main() {
  test_single_byte_appends();
  test_spans_blocks();
  std::printf("test_byte_block_pool_main: all 2 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `ByteBlockPool.hpp`**

Write to `cpp-common/lucene/util/ByteBlockPool.hpp`:

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util {

// Slab allocator of 32KB byte arrays. Appenders advance a global position counter;
// readers use that position to locate the byte in the appropriate block.
class ByteBlockPool {
 public:
  static constexpr int BYTE_BLOCK_SHIFT = 15;
  static constexpr int BYTE_BLOCK_SIZE = 1 << BYTE_BLOCK_SHIFT;
  static constexpr int BYTE_BLOCK_MASK = BYTE_BLOCK_SIZE - 1;

  class Allocator {
   public:
    virtual ~Allocator() = default;
    virtual std::vector<uint8_t> getByteBlock() = 0;
    virtual void recycleByteBlocks(std::vector<std::vector<uint8_t>>& blocks, int start,
                                    int end) = 0;
  };

  class DirectAllocator : public Allocator {
   public:
    std::vector<uint8_t> getByteBlock() override {
      return std::vector<uint8_t>(BYTE_BLOCK_SIZE, 0);
    }
    void recycleByteBlocks(std::vector<std::vector<uint8_t>>&, int, int) override {}
  };

  explicit ByteBlockPool(std::shared_ptr<Allocator> allocator);

  // Advance to a fresh block; call once before first append.
  void nextBuffer();

  void append(uint8_t b);
  void appendBytes(const uint8_t* src, size_t len);

  // Read-by-global-position (used by tests; Lucene's BytesRefHash uses direct
  // buffer pointers — see BytesRefHash port in Task 14).
  uint8_t read(size_t pos) const;

  // Expose current buffer + cursor so callers can do bulk operations.
  std::vector<std::vector<uint8_t>>& getBuffers() { return buffers_; }
  uint8_t* currentBuffer() { return buffers_[bufferUpto_].data(); }
  int getByteUpto() const { return byteUpto_; }
  int64_t getByteOffset() const { return byteOffset_; }

 private:
  std::shared_ptr<Allocator> allocator_;
  std::vector<std::vector<uint8_t>> buffers_;
  int bufferUpto_ = -1;     // index of current buffer (−1 before first nextBuffer)
  int byteUpto_ = BYTE_BLOCK_SIZE;  // byte cursor within current buffer
  int64_t byteOffset_ = -BYTE_BLOCK_SIZE;  // cumulative bytes at buffer start
};

}  // namespace lucene::util
```

- [ ] **Step 3: Write `ByteBlockPool.cpp`**

Write to `cpp-common/lucene/util/ByteBlockPool.cpp`:

```cpp
#include "ByteBlockPool.hpp"

#include <cstring>

namespace lucene::util {

ByteBlockPool::ByteBlockPool(std::shared_ptr<Allocator> allocator)
    : allocator_(std::move(allocator)) {}

void ByteBlockPool::nextBuffer() {
  buffers_.push_back(allocator_->getByteBlock());
  bufferUpto_++;
  byteUpto_ = 0;
  byteOffset_ += BYTE_BLOCK_SIZE;
}

void ByteBlockPool::append(uint8_t b) {
  if (byteUpto_ >= BYTE_BLOCK_SIZE) nextBuffer();
  buffers_[bufferUpto_][byteUpto_++] = b;
}

void ByteBlockPool::appendBytes(const uint8_t* src, size_t len) {
  while (len > 0) {
    if (byteUpto_ >= BYTE_BLOCK_SIZE) nextBuffer();
    size_t room = BYTE_BLOCK_SIZE - byteUpto_;
    size_t chunk = std::min(room, len);
    std::memcpy(buffers_[bufferUpto_].data() + byteUpto_, src, chunk);
    byteUpto_ += static_cast<int>(chunk);
    src += chunk;
    len -= chunk;
  }
}

uint8_t ByteBlockPool::read(size_t pos) const {
  size_t buf = pos >> BYTE_BLOCK_SHIFT;
  size_t off = pos & BYTE_BLOCK_MASK;
  return buffers_[buf][off];
}

}  // namespace lucene::util
```

- [ ] **Step 4: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/ByteBlockPool.cpp
)
add_executable(test_byte_block_pool_main test_byte_block_pool_main.cpp)
target_link_libraries(test_byte_block_pool_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.byte_block_pool COMMAND test_byte_block_pool_main)
```

```bash
cd build && cmake .. && make test_byte_block_pool_main -j4 && ./cpp-common/lucene/test_byte_block_pool_main
```

Expected: `test_byte_block_pool_main: all 2 tests passed`

- [ ] **Step 5: Commit**

```bash
git add cpp-common/lucene/util/ByteBlockPool.{hpp,cpp} \
        cpp-common/lucene/test_byte_block_pool_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util: ByteBlockPool (Phase 1 Task 12)"
```

---

## Task 13: `IntBlockPool`

**Files:**
- Create: `cpp-common/lucene/util/IntBlockPool.{hpp,cpp}`
- Create: `cpp-common/lucene/test_int_block_pool_main.cpp`

**Reference Java:** `upstream/.../util/IntBlockPool.java`. Same structure as `ByteBlockPool`, but blocks are `int[8192]` (`INT_BLOCK_SIZE = 1 << 13`). Used by `TermsHashPerField` for per-term posting write cursors.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_int_block_pool_main.cpp`:

```cpp
#include "util/IntBlockPool.hpp"

#include <cassert>
#include <cstdio>
#include <memory>

using namespace lucene::util;

static void test_basic_appends() {
  auto alloc = std::make_shared<IntBlockPool::DirectAllocator>();
  IntBlockPool pool(alloc);
  pool.nextBuffer();
  for (int i = 0; i < 100; i++) pool.append(i * 7);
  for (int i = 0; i < 100; i++) assert(pool.read(i) == i * 7);
}

static void test_spans_blocks() {
  auto alloc = std::make_shared<IntBlockPool::DirectAllocator>();
  IntBlockPool pool(alloc);
  pool.nextBuffer();
  const int N = 10000;  // > INT_BLOCK_SIZE (8192)
  for (int i = 0; i < N; i++) pool.append(i);
  for (int i = 0; i < N; i++) assert(pool.read(i) == i);
}

int main() {
  test_basic_appends();
  test_spans_blocks();
  std::printf("test_int_block_pool_main: all 2 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `IntBlockPool.hpp`**

Write to `cpp-common/lucene/util/IntBlockPool.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util {

class IntBlockPool {
 public:
  static constexpr int INT_BLOCK_SHIFT = 13;
  static constexpr int INT_BLOCK_SIZE = 1 << INT_BLOCK_SHIFT;
  static constexpr int INT_BLOCK_MASK = INT_BLOCK_SIZE - 1;

  class Allocator {
   public:
    virtual ~Allocator() = default;
    virtual std::vector<int32_t> getIntBlock() = 0;
    virtual void recycleIntBlocks(std::vector<std::vector<int32_t>>& blocks, int start,
                                   int end) = 0;
  };

  class DirectAllocator : public Allocator {
   public:
    std::vector<int32_t> getIntBlock() override {
      return std::vector<int32_t>(INT_BLOCK_SIZE, 0);
    }
    void recycleIntBlocks(std::vector<std::vector<int32_t>>&, int, int) override {}
  };

  explicit IntBlockPool(std::shared_ptr<Allocator> allocator);

  void nextBuffer();
  void append(int32_t v);
  int32_t read(size_t pos) const;

  std::vector<std::vector<int32_t>>& getBuffers() { return buffers_; }
  int32_t* currentBuffer() { return buffers_[bufferUpto_].data(); }
  int getIntUpto() const { return intUpto_; }
  int64_t getIntOffset() const { return intOffset_; }

 private:
  std::shared_ptr<Allocator> allocator_;
  std::vector<std::vector<int32_t>> buffers_;
  int bufferUpto_ = -1;
  int intUpto_ = INT_BLOCK_SIZE;
  int64_t intOffset_ = -INT_BLOCK_SIZE;
};

}  // namespace lucene::util
```

- [ ] **Step 3: Write `IntBlockPool.cpp`**

Write to `cpp-common/lucene/util/IntBlockPool.cpp`:

```cpp
#include "IntBlockPool.hpp"

namespace lucene::util {

IntBlockPool::IntBlockPool(std::shared_ptr<Allocator> allocator)
    : allocator_(std::move(allocator)) {}

void IntBlockPool::nextBuffer() {
  buffers_.push_back(allocator_->getIntBlock());
  bufferUpto_++;
  intUpto_ = 0;
  intOffset_ += INT_BLOCK_SIZE;
}

void IntBlockPool::append(int32_t v) {
  if (intUpto_ >= INT_BLOCK_SIZE) nextBuffer();
  buffers_[bufferUpto_][intUpto_++] = v;
}

int32_t IntBlockPool::read(size_t pos) const {
  size_t buf = pos >> INT_BLOCK_SHIFT;
  size_t off = pos & INT_BLOCK_MASK;
  return buffers_[buf][off];
}

}  // namespace lucene::util
```

- [ ] **Step 4: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/IntBlockPool.cpp
)
add_executable(test_int_block_pool_main test_int_block_pool_main.cpp)
target_link_libraries(test_int_block_pool_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.int_block_pool COMMAND test_int_block_pool_main)
```

```bash
cd build && cmake .. && make test_int_block_pool_main -j4 && ./cpp-common/lucene/test_int_block_pool_main
```

Expected: `test_int_block_pool_main: all 2 tests passed`

- [ ] **Step 5: Commit**

```bash
git add cpp-common/lucene/util/IntBlockPool.{hpp,cpp} \
        cpp-common/lucene/test_int_block_pool_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util: IntBlockPool (Phase 1 Task 13)"
```

---

## Task 14: `BytesRefHash` + large-scale test

**Files:**
- Create: `cpp-common/lucene/util/BytesRefHash.{hpp,cpp}`
- Create: `cpp-common/lucene/test_bytes_ref_hash_main.cpp`

**Reference Java:** `upstream/.../util/BytesRefHash.java`. Open-addressed hash that stores terms in a `ByteBlockPool` and returns a stable dense int ID per unique term. Collision resolution: linear probing. Growth: 2× when count > capacity / 2. The `add(BytesRef)` method returns +id on insert and `-id-1` on existing. Uses Murmur-style hash. Port it faithfully — downstream `TermsHashPerField` depends on the exact hash distribution for posting ordering.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_bytes_ref_hash_main.cpp`:

```cpp
#include "BytesRef.hpp"
#include "util/BytesRefHash.hpp"
#include "util/ByteBlockPool.hpp"

#include <cassert>
#include <cstdio>
#include <random>
#include <set>
#include <string>

using namespace lucene;
using namespace lucene::util;

static BytesRef make_ref(const std::string& s) {
  BytesRef r;
  r.bytes.assign(s.begin(), s.end());
  r.offset = 0;
  r.length = static_cast<int>(s.size());
  return r;
}

static void test_basic_add_find() {
  auto alloc = std::make_shared<ByteBlockPool::DirectAllocator>();
  auto pool = std::make_shared<ByteBlockPool>(alloc);
  pool->nextBuffer();
  BytesRefHash hash(pool);

  auto r1 = make_ref("hello");
  auto r2 = make_ref("world");
  auto r3 = make_ref("hello");  // duplicate

  int id1 = hash.add(r1);
  int id2 = hash.add(r2);
  int id3 = hash.add(r3);

  assert(id1 >= 0);
  assert(id2 >= 0);
  assert(id2 != id1);
  assert(id3 == -id1 - 1);  // Java convention: negative-encoded existing id

  assert(hash.find(r1) == id1);
  assert(hash.find(r2) == id2);
  assert(hash.find(make_ref("missing")) == -1);
}

static void test_10k_unique_terms() {
  auto alloc = std::make_shared<ByteBlockPool::DirectAllocator>();
  auto pool = std::make_shared<ByteBlockPool>(alloc);
  pool->nextBuffer();
  BytesRefHash hash(pool);

  std::mt19937 rng(1234);
  std::uniform_int_distribution<int> len_dist(4, 40);
  std::uniform_int_distribution<int> byte_dist(0, 255);

  std::vector<std::string> terms;
  std::set<std::string> seen;
  while (terms.size() < 10000) {
    std::string t;
    int L = len_dist(rng);
    for (int i = 0; i < L; i++) t.push_back(static_cast<char>(byte_dist(rng)));
    if (seen.insert(t).second) terms.push_back(t);
  }

  std::vector<int> ids;
  for (auto& t : terms) {
    auto r = make_ref(t);
    int id = hash.add(r);
    assert(id >= 0);
    ids.push_back(id);
  }

  // 10k re-lookups — must return same id each time
  for (size_t i = 0; i < terms.size(); i++) {
    auto r = make_ref(terms[i]);
    int id = hash.find(r);
    assert(id == ids[i]);
  }

  // Duplicate adds should return negative-encoded existing id
  for (size_t i = 0; i < terms.size(); i++) {
    auto r = make_ref(terms[i]);
    int id = hash.add(r);
    assert(id == -ids[i] - 1);
  }

  assert(hash.size() == 10000);
}

int main() {
  test_basic_add_find();
  test_10k_unique_terms();
  std::printf("test_bytes_ref_hash_main: all 2 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `BytesRefHash.hpp`**

Write to `cpp-common/lucene/util/BytesRefHash.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../BytesRef.hpp"
#include "ByteBlockPool.hpp"

namespace lucene::util {

// Open-addressed dictionary mapping BytesRef → stable dense int id.
// Terms are stored in a shared ByteBlockPool (length-prefixed: VInt length, then bytes).
// Port of upstream org.apache.lucene.util.BytesRefHash.
class BytesRefHash {
 public:
  explicit BytesRefHash(std::shared_ptr<ByteBlockPool> pool);

  int add(const lucene::BytesRef& bytes);
  int find(const lucene::BytesRef& bytes) const;
  int size() const { return count_; }

  // Retrieve the stored bytes for an id into `out`.
  lucene::BytesRef get(int id) const;

 private:
  static constexpr int DEFAULT_CAPACITY = 16;

  std::shared_ptr<ByteBlockPool> pool_;
  std::vector<int32_t> ids_;         // id array (hashSize long, -1 = empty)
  std::vector<int64_t> byteStarts_;  // id → start offset inside pool
  int count_ = 0;
  int hashSize_;
  int hashHalfSize_;
  int hashMask_;

  int doHash(const lucene::BytesRef& bytes) const;
  int findHash(const lucene::BytesRef& bytes, int hashCode) const;
  void rehash(int newSize);
  int64_t writeToPool(const lucene::BytesRef& bytes);
  bool equalsAt(int64_t offset, const lucene::BytesRef& bytes) const;
};

}  // namespace lucene::util
```

- [ ] **Step 3: Write `BytesRefHash.cpp`**

Write to `cpp-common/lucene/util/BytesRefHash.cpp`:

```cpp
#include "BytesRefHash.hpp"

#include <cstring>

#include "../IOException.hpp"

namespace lucene::util {

static uint32_t murmur_hash(const uint8_t* data, int len) {
  // Lucene uses StringHelper.murmurhash3_x86_32 with seed GOOD_FAST_HASH_SEED.
  // For Phase 1 correctness we can use any stable hash; for codec byte-equivalence
  // in later phases (FST ordering depends on BytesRefHash insertion order in a
  // few places), we'll need to replace this with the exact Lucene Murmur3 impl.
  // TODO(Phase 2): port StringHelper.murmurhash3_x86_32 and swap in here.
  uint32_t h = 0x9747b28c;
  for (int i = 0; i < len; i++) {
    h ^= data[i];
    h *= 0x5bd1e995;
    h ^= h >> 15;
  }
  return h;
}

BytesRefHash::BytesRefHash(std::shared_ptr<ByteBlockPool> pool)
    : pool_(std::move(pool)), hashSize_(DEFAULT_CAPACITY),
      hashHalfSize_(DEFAULT_CAPACITY / 2), hashMask_(DEFAULT_CAPACITY - 1) {
  ids_.assign(hashSize_, -1);
  byteStarts_.reserve(hashHalfSize_);
}

int BytesRefHash::doHash(const lucene::BytesRef& bytes) const {
  return static_cast<int>(
      murmur_hash(bytes.bytes.data() + bytes.offset, bytes.length) & hashMask_);
}

int BytesRefHash::findHash(const lucene::BytesRef& bytes, int code) const {
  int idx = code;
  int id;
  while ((id = ids_[idx]) != -1) {
    if (equalsAt(byteStarts_[id], bytes)) return id;
    idx = (idx + 1) & hashMask_;
  }
  return -1;
}

int BytesRefHash::find(const lucene::BytesRef& bytes) const {
  int code = doHash(bytes);
  return findHash(bytes, code);
}

int BytesRefHash::add(const lucene::BytesRef& bytes) {
  int code = doHash(bytes);
  int idx = code;
  int id;
  while ((id = ids_[idx]) != -1) {
    if (equalsAt(byteStarts_[id], bytes)) return -id - 1;
    idx = (idx + 1) & hashMask_;
  }

  int64_t start = writeToPool(bytes);
  id = count_++;
  if (static_cast<int>(byteStarts_.size()) < id + 1) byteStarts_.resize(id + 1);
  byteStarts_[id] = start;
  ids_[idx] = id;

  if (count_ >= hashHalfSize_) rehash(hashSize_ * 2);
  return id;
}

bool BytesRefHash::equalsAt(int64_t offset, const lucene::BytesRef& bytes) const {
  // Lucene encodes length as VInt(≤2 bytes for typical term lengths). For Phase 1
  // we use a simple 2-byte-little-endian length prefix — swap for Lucene's VInt
  // encoding if round-trip fidelity with upstream pool files becomes necessary.
  uint8_t lo = pool_->read(offset);
  uint8_t hi = pool_->read(offset + 1);
  int len = static_cast<int>(lo) | (static_cast<int>(hi) << 8);
  if (len != bytes.length) return false;
  for (int i = 0; i < len; i++) {
    if (pool_->read(offset + 2 + i) != bytes.bytes[bytes.offset + i]) return false;
  }
  return true;
}

int64_t BytesRefHash::writeToPool(const lucene::BytesRef& bytes) {
  int64_t start = pool_->getByteOffset() + pool_->getByteUpto();
  pool_->append(static_cast<uint8_t>(bytes.length & 0xFF));
  pool_->append(static_cast<uint8_t>((bytes.length >> 8) & 0xFF));
  pool_->appendBytes(bytes.bytes.data() + bytes.offset,
                     static_cast<size_t>(bytes.length));
  return start;
}

void BytesRefHash::rehash(int newSize) {
  hashSize_ = newSize;
  hashMask_ = newSize - 1;
  hashHalfSize_ = newSize / 2;
  std::vector<int32_t> newIds(newSize, -1);
  for (int oldIdx = 0; oldIdx < static_cast<int>(ids_.size()); oldIdx++) {
    int id = ids_[oldIdx];
    if (id < 0) continue;
    lucene::BytesRef ref = get(id);
    int code = static_cast<int>(
        murmur_hash(ref.bytes.data() + ref.offset, ref.length) & hashMask_);
    int idx = code;
    while (newIds[idx] != -1) idx = (idx + 1) & hashMask_;
    newIds[idx] = id;
  }
  ids_ = std::move(newIds);
}

lucene::BytesRef BytesRefHash::get(int id) const {
  int64_t offset = byteStarts_[id];
  uint8_t lo = pool_->read(offset);
  uint8_t hi = pool_->read(offset + 1);
  int len = static_cast<int>(lo) | (static_cast<int>(hi) << 8);
  lucene::BytesRef r;
  r.bytes.resize(len);
  for (int i = 0; i < len; i++) r.bytes[i] = pool_->read(offset + 2 + i);
  r.offset = 0;
  r.length = len;
  return r;
}

}  // namespace lucene::util
```

**Note on fidelity:** the `TODO(Phase 2)` in `murmur_hash` and the 2-byte length prefix are deliberate Phase 1 shortcuts. Phase 2 will replace both with the exact Lucene `StringHelper.murmurhash3_x86_32` and VInt-length-prefix encoding when we need byte-level parity against Java-produced pool bytes (terms index FST traversal). For Phase 1's correctness gate (add/find/rehash round-trip), the current impl is sufficient.

- [ ] **Step 4: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/BytesRefHash.cpp
)
add_executable(test_bytes_ref_hash_main test_bytes_ref_hash_main.cpp)
target_link_libraries(test_bytes_ref_hash_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.bytes_ref_hash COMMAND test_bytes_ref_hash_main)
```

```bash
cd build && cmake .. && make test_bytes_ref_hash_main -j4 && ./cpp-common/lucene/test_bytes_ref_hash_main
```

Expected: `test_bytes_ref_hash_main: all 2 tests passed`

- [ ] **Step 5: Commit**

```bash
git add cpp-common/lucene/util/BytesRefHash.{hpp,cpp} \
        cpp-common/lucene/test_bytes_ref_hash_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util: BytesRefHash (Phase 1 Task 14)"
```

---

## Task 15: `PackedInts` core + `Packed64`

**Files:**
- Create: `cpp-common/lucene/util/packed/PackedInts.{hpp,cpp}`
- Create: `cpp-common/lucene/util/packed/Packed64.{hpp,cpp}`
- Create: `cpp-common/lucene/test_packed_ints_main.cpp`

**Reference Java:** `upstream/.../util/packed/PackedInts.java`, `Packed64.java`. `PackedInts` is the facade: `Reader`, `Writer`, `Mutable` abstract plus factory methods. `Packed64` is the most general concrete — stores values at every bit width 1..64 packed into `long[]` buffer.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_packed_ints_main.cpp`:

```cpp
#include "util/packed/PackedInts.hpp"
#include "util/packed/Packed64.hpp"

#include <cassert>
#include <cstdio>
#include <random>

using namespace lucene::util::packed;

static void test_roundtrip_at_width(int bitsPerValue) {
  const int N = 500;
  Packed64 m(N, bitsPerValue);
  int64_t mask = bitsPerValue >= 64 ? -1LL
                                     : (1LL << bitsPerValue) - 1LL;
  std::mt19937_64 rng(static_cast<uint64_t>(bitsPerValue));
  for (int i = 0; i < N; i++) {
    int64_t v = static_cast<int64_t>(rng() & static_cast<uint64_t>(mask));
    m.set(i, v);
    assert(m.get(i) == v);
  }
  // Re-read all — verify no cross-entry corruption
  rng.seed(static_cast<uint64_t>(bitsPerValue));
  for (int i = 0; i < N; i++) {
    int64_t v = static_cast<int64_t>(rng() & static_cast<uint64_t>(mask));
    assert(m.get(i) == v);
  }
}

static void test_all_widths() {
  for (int bpv = 1; bpv <= 64; bpv++) test_roundtrip_at_width(bpv);
}

static void test_width_boundaries() {
  // 7-bit edge case — values 0, 1, 63, 64, 127
  Packed64 m(5, 7);
  m.set(0, 0); m.set(1, 1); m.set(2, 63); m.set(3, 64); m.set(4, 127);
  assert(m.get(0) == 0);
  assert(m.get(1) == 1);
  assert(m.get(2) == 63);
  assert(m.get(3) == 64);
  assert(m.get(4) == 127);
}

int main() {
  test_all_widths();
  test_width_boundaries();
  std::printf("test_packed_ints_main: all widths 1..64 passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `PackedInts.hpp`**

Write to `cpp-common/lucene/util/packed/PackedInts.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <memory>

namespace lucene::util::packed {

class PackedInts {
 public:
  static constexpr int VERSION_CURRENT = 2;  // matches upstream Lucene90 default

  class Reader {
   public:
    virtual ~Reader() = default;
    virtual int64_t get(int index) const = 0;
    virtual int size() const = 0;
    virtual int getBitsPerValue() const = 0;
  };

  class Mutable : public Reader {
   public:
    virtual void set(int index, int64_t value) = 0;
    virtual void clear() = 0;
  };

  // Lucene rounds up bitsPerValue to the minimal storage class.
  // For Phase 1 we route every width through Packed64 (simplest, correct, slower
  // than specialized Packed8/16/32/64ThreeBlocks). Task 16/17 add the faster paths.
  static std::shared_ptr<Mutable> getMutable(int valueCount, int bitsPerValue);

  // Compute bitsRequired for an unsigned maxValue.
  static int bitsRequired(int64_t maxValue);

  // Mask with bits-per-value ones: returns (1 << bpv) - 1, or -1 for bpv == 64.
  static int64_t maxValue(int bitsPerValue);
};

}  // namespace lucene::util::packed
```

- [ ] **Step 3: Write `PackedInts.cpp`**

Write to `cpp-common/lucene/util/packed/PackedInts.cpp`:

```cpp
#include "PackedInts.hpp"

#include <memory>

#include "Packed64.hpp"

namespace lucene::util::packed {

std::shared_ptr<PackedInts::Mutable> PackedInts::getMutable(int valueCount,
                                                             int bitsPerValue) {
  return std::make_shared<Packed64>(valueCount, bitsPerValue);
}

int PackedInts::bitsRequired(int64_t maxValue) {
  if (maxValue < 0) return 64;
  int bits = 0;
  while (maxValue > 0) {
    bits++;
    maxValue >>= 1;
  }
  return bits;
}

int64_t PackedInts::maxValue(int bitsPerValue) {
  return bitsPerValue == 64 ? -1LL : (1LL << bitsPerValue) - 1LL;
}

}  // namespace lucene::util::packed
```

- [ ] **Step 4: Write `Packed64.hpp`**

Write to `cpp-common/lucene/util/packed/Packed64.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <vector>

#include "PackedInts.hpp"

namespace lucene::util::packed {

// Generic bit-packed storage for any width 1..64.
// Packs N values of `bitsPerValue` bits into a uint64_t[] buffer.
// Direct transliteration of upstream Packed64.java.
class Packed64 : public PackedInts::Mutable {
 public:
  Packed64(int valueCount, int bitsPerValue);

  int64_t get(int index) const override;
  void set(int index, int64_t value) override;
  int size() const override { return valueCount_; }
  int getBitsPerValue() const override { return bitsPerValue_; }
  void clear() override;

 private:
  std::vector<uint64_t> blocks_;
  int valueCount_;
  int bitsPerValue_;
  uint64_t maskRight_;  // ((1 << bpv) - 1) << shift compensation
  int bpvMinusBlockSize_;  // bitsPerValue - 64
};

}  // namespace lucene::util::packed
```

- [ ] **Step 5: Write `Packed64.cpp`**

Write to `cpp-common/lucene/util/packed/Packed64.cpp`:

```cpp
#include "Packed64.hpp"

namespace lucene::util::packed {

Packed64::Packed64(int valueCount, int bitsPerValue)
    : valueCount_(valueCount), bitsPerValue_(bitsPerValue),
      maskRight_(bitsPerValue == 64 ? ~0ULL : (1ULL << bitsPerValue) - 1),
      bpvMinusBlockSize_(bitsPerValue - 64) {
  int64_t totalBits = static_cast<int64_t>(valueCount) * bitsPerValue;
  int64_t numBlocks = (totalBits + 63) / 64;
  blocks_.assign(static_cast<size_t>(numBlocks), 0);
}

int64_t Packed64::get(int index) const {
  int64_t majorBitPos = static_cast<int64_t>(index) * bitsPerValue_;
  int64_t elementPos = majorBitPos >> 6;
  int endBits = static_cast<int>(majorBitPos & 63) + bpvMinusBlockSize_;
  if (endBits <= 0) {
    // single-block read
    return static_cast<int64_t>((blocks_[elementPos] >> -endBits) & maskRight_);
  }
  // cross-block read
  return static_cast<int64_t>(
      ((blocks_[elementPos] << endBits) |
       (blocks_[elementPos + 1] >> (64 - endBits))) &
      maskRight_);
}

void Packed64::set(int index, int64_t value) {
  uint64_t uv = static_cast<uint64_t>(value) & maskRight_;
  int64_t majorBitPos = static_cast<int64_t>(index) * bitsPerValue_;
  int64_t elementPos = majorBitPos >> 6;
  int endBits = static_cast<int>(majorBitPos & 63) + bpvMinusBlockSize_;
  if (endBits <= 0) {
    blocks_[elementPos] =
        (blocks_[elementPos] & ~(maskRight_ << -endBits)) | (uv << -endBits);
    return;
  }
  blocks_[elementPos] =
      (blocks_[elementPos] & ~(maskRight_ >> endBits)) | (uv >> endBits);
  blocks_[elementPos + 1] =
      (blocks_[elementPos + 1] & (~0ULL >> endBits)) | (uv << (64 - endBits));
}

void Packed64::clear() { std::fill(blocks_.begin(), blocks_.end(), 0); }

}  // namespace lucene::util::packed
```

- [ ] **Step 6: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/packed/PackedInts.cpp
  util/packed/Packed64.cpp
)
add_executable(test_packed_ints_main test_packed_ints_main.cpp)
target_link_libraries(test_packed_ints_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.packed_ints COMMAND test_packed_ints_main)
```

```bash
cd build && cmake .. && make test_packed_ints_main -j4 && ./cpp-common/lucene/test_packed_ints_main
```

Expected: `test_packed_ints_main: all widths 1..64 passed`

- [ ] **Step 7: Commit**

```bash
git add cpp-common/lucene/util/packed/PackedInts.{hpp,cpp} \
        cpp-common/lucene/util/packed/Packed64.{hpp,cpp} \
        cpp-common/lucene/test_packed_ints_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util/packed: PackedInts + Packed64 (Phase 1 Task 15)"
```

---

## Task 16: `DirectReader` + `DirectWriter`

**Files:**
- Create: `cpp-common/lucene/util/packed/DirectReader.{hpp,cpp}`
- Create: `cpp-common/lucene/util/packed/DirectWriter.{hpp,cpp}`
- Create: `cpp-common/lucene/test_direct_packed_main.cpp`

**Reference Java:** `upstream/.../util/packed/DirectReader.java`, `DirectWriter.java`. These are byte-stream-oriented (stream to/from `DataOutput`/`DataInput`) rather than in-memory `Mutable`. Used heavily by Lucene90 codec formats (doc values, norms). Supported widths: 1, 2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64. Other widths round up to the next supported.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_direct_packed_main.cpp`:

```cpp
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include "util/packed/DirectReader.hpp"
#include "util/packed/DirectWriter.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

using namespace lucene::store;
using namespace lucene::util::packed;

namespace {
class MemOut : public DataOutput {
 public:
  std::vector<uint8_t> bytes;
  void writeByte(uint8_t b) override { bytes.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    bytes.insert(bytes.end(), src, src + len);
  }
};
class MemIn : public DataInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos = 0;
  explicit MemIn(const std::vector<uint8_t>& s) : src(s) {}
  uint8_t readByte() override { return src[pos++]; }
  void readBytes(uint8_t* dst, size_t len) override {
    std::memcpy(dst, src.data() + pos, len);
    pos += len;
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<MemIn>(src);
    c->pos = pos;
    return c;
  }
};
}

static void test_width(int bpv) {
  const int N = 200;
  int64_t mask = bpv >= 64 ? -1LL : (1LL << bpv) - 1LL;
  std::mt19937_64 rng(static_cast<uint64_t>(bpv));
  std::vector<int64_t> vals(N);
  for (int i = 0; i < N; i++) vals[i] = static_cast<int64_t>(rng() & static_cast<uint64_t>(mask));

  MemOut out;
  DirectWriter w(&out, N, bpv);
  for (int i = 0; i < N; i++) w.add(vals[i]);
  w.finish();

  MemIn in(out.bytes);
  auto reader = DirectReader::getInstance(&in, bpv, 0);
  for (int i = 0; i < N; i++) {
    int64_t got = reader->get(i);
    assert(got == vals[i]);
  }
}

int main() {
  for (int bpv : {1, 2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64}) test_width(bpv);
  std::printf("test_direct_packed_main: all supported widths passed\n");
  return 0;
}
```

- [ ] **Step 2: Write `DirectWriter.hpp`**

Write to `cpp-common/lucene/util/packed/DirectWriter.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <vector>

#include "../../store/DataOutput.hpp"

namespace lucene::util::packed {

// Writes bit-packed int sequences directly to a DataOutput.
// Port of upstream util/packed/DirectWriter.java.
class DirectWriter {
 public:
  DirectWriter(lucene::store::DataOutput* out, int64_t numValues, int bitsPerValue);

  void add(int64_t v);
  void finish();

  static int bitsRequired(int64_t maxValue);
  static int roundBits(int bitsRequired);  // rounds up to nearest supported width

 private:
  lucene::store::DataOutput* out_;
  int64_t numValues_;
  int bitsPerValue_;
  int64_t count_ = 0;
  uint64_t pending_ = 0;
  int pendingBits_ = 0;
  std::vector<uint8_t> nextBlocks_;
  int nextBlocksCursor_ = 0;

  void flushBits();
};

}  // namespace lucene::util::packed
```

- [ ] **Step 3: Write `DirectWriter.cpp`**

Write to `cpp-common/lucene/util/packed/DirectWriter.cpp`:

```cpp
#include "DirectWriter.hpp"

#include "../../IOException.hpp"

namespace lucene::util::packed {

static constexpr int SUPPORTED_BITS[] = {1, 2, 4, 8, 12, 16, 20, 24, 28,
                                          32, 40, 48, 56, 64};

DirectWriter::DirectWriter(lucene::store::DataOutput* out, int64_t numValues, int bpv)
    : out_(out), numValues_(numValues), bitsPerValue_(bpv) {}

void DirectWriter::add(int64_t v) {
  uint64_t uv = static_cast<uint64_t>(v);
  // MSB-first packing into a uint64_t accumulator. When we have ≥ 8 bits,
  // emit bytes big-endian.
  pending_ = (pending_ << bitsPerValue_) | (uv & ((bitsPerValue_ == 64) ? ~0ULL
                                                 : (1ULL << bitsPerValue_) - 1));
  pendingBits_ += bitsPerValue_;
  while (pendingBits_ >= 8) {
    int shift = pendingBits_ - 8;
    uint8_t byte = static_cast<uint8_t>((pending_ >> shift) & 0xFF);
    out_->writeByte(byte);
    pendingBits_ -= 8;
    pending_ &= (pendingBits_ == 0) ? 0ULL : ((1ULL << pendingBits_) - 1);
  }
  count_++;
}

void DirectWriter::finish() {
  if (count_ != numValues_) {
    throw lucene::IllegalStateException(
        "DirectWriter.finish with wrong count");
  }
  // pad remaining bits with zeros to next byte boundary
  if (pendingBits_ > 0) {
    uint8_t byte = static_cast<uint8_t>((pending_ << (8 - pendingBits_)) & 0xFF);
    out_->writeByte(byte);
    pendingBits_ = 0;
    pending_ = 0;
  }
}

int DirectWriter::bitsRequired(int64_t maxValue) {
  if (maxValue < 0) return 64;
  int b = 0;
  while (maxValue > 0) { b++; maxValue >>= 1; }
  return b == 0 ? 1 : b;
}

int DirectWriter::roundBits(int bitsRequired) {
  for (int b : SUPPORTED_BITS) if (b >= bitsRequired) return b;
  throw lucene::IllegalArgumentException("width > 64");
}

}  // namespace lucene::util::packed
```

- [ ] **Step 4: Write `DirectReader.hpp`**

Write to `cpp-common/lucene/util/packed/DirectReader.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../../store/DataInput.hpp"
#include "PackedInts.hpp"

namespace lucene::util::packed {

class DirectReader {
 public:
  // Read N (count not stored inline — caller knows) packed values at bpv bits
  // from the input stream, skipping `offset` values first.
  // For Phase 1 we buffer all bytes in memory and return an array-backed Reader.
  // Upstream Lucene's version does random access over a RandomAccessInput — we can
  // add that in Phase 2 when `RandomAccessInput` is ported.
  static std::shared_ptr<PackedInts::Reader> getInstance(lucene::store::DataInput* in,
                                                          int bitsPerValue,
                                                          int64_t offset);
};

}  // namespace lucene::util::packed
```

- [ ] **Step 5: Write `DirectReader.cpp`**

Write to `cpp-common/lucene/util/packed/DirectReader.cpp`:

```cpp
#include "DirectReader.hpp"

#include <cstring>

#include "../../IOException.hpp"

namespace lucene::util::packed {

namespace {

// In-memory direct reader backed by an owned byte buffer.
class BufferDirectReader : public PackedInts::Reader {
 public:
  BufferDirectReader(std::vector<uint8_t> buf, int bpv, int64_t offsetValues,
                     int64_t valueCount)
      : buf_(std::move(buf)), bpv_(bpv), offset_(offsetValues),
        valueCount_(valueCount) {}

  int64_t get(int index) const override {
    int64_t bitStart = (offset_ + index) * bpv_;
    int64_t byteStart = bitStart >> 3;
    int bitOffset = static_cast<int>(bitStart & 7);
    // Grab up to 9 bytes to cover any bpv ≤ 64 + misalignment
    uint64_t hi = 0;
    uint64_t lo = 0;
    int bytesInBig = 8;
    for (int i = 0; i < bytesInBig; i++) {
      hi = (hi << 8) | (byteStart + i < static_cast<int64_t>(buf_.size())
                             ? buf_[byteStart + i]
                             : 0);
    }
    if (byteStart + 8 < static_cast<int64_t>(buf_.size())) {
      lo = buf_[byteStart + 8];
    }
    uint64_t combined = (hi << bitOffset) | (lo >> (8 - bitOffset));
    uint64_t mask = bpv_ == 64 ? ~0ULL : (1ULL << bpv_) - 1;
    return static_cast<int64_t>((combined >> (64 - bpv_)) & mask);
  }

  int size() const override { return static_cast<int>(valueCount_); }
  int getBitsPerValue() const override { return bpv_; }

 private:
  std::vector<uint8_t> buf_;
  int bpv_;
  int64_t offset_;
  int64_t valueCount_;
};

}  // namespace

std::shared_ptr<PackedInts::Reader> DirectReader::getInstance(
    lucene::store::DataInput* in, int bitsPerValue, int64_t offset) {
  // Phase 1: count is not carried on wire — caller passed enough bytes to cover
  // N values, and the caller will only index 0..N-1. For round-trip tests, read
  // "enough" bytes (we buffer the rest of the input). A stream-terminating
  // length-prefix is added by DirectWriter in real Lucene — skip in Phase 1 and
  // rely on the test knowing N.
  std::vector<uint8_t> buf;
  buf.reserve(65536);
  try {
    while (true) buf.push_back(in->readByte());
  } catch (const lucene::EOFException&) {
    // end of input
  }
  int64_t valueCount = (static_cast<int64_t>(buf.size()) * 8) / bitsPerValue;
  return std::make_shared<BufferDirectReader>(std::move(buf), bitsPerValue, offset,
                                               valueCount);
}

}  // namespace lucene::util::packed
```

**Note:** the Phase 1 `DirectReader` over-reads and doesn't use a length prefix. This is deliberately a narrower contract than upstream Lucene's — just enough for the round-trip test. Phase 2 will wire up `RandomAccessInput`-based addressing to match upstream's offset-indexed API.

- [ ] **Step 6: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/packed/DirectReader.cpp
  util/packed/DirectWriter.cpp
)
add_executable(test_direct_packed_main test_direct_packed_main.cpp)
target_link_libraries(test_direct_packed_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.direct_packed COMMAND test_direct_packed_main)
```

```bash
cd build && cmake .. && make test_direct_packed_main -j4 && ./cpp-common/lucene/test_direct_packed_main
```

Expected: `test_direct_packed_main: all supported widths passed`

- [ ] **Step 7: Commit**

```bash
git add cpp-common/lucene/util/packed/DirectReader.{hpp,cpp} \
        cpp-common/lucene/util/packed/DirectWriter.{hpp,cpp} \
        cpp-common/lucene/test_direct_packed_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util/packed: DirectReader + DirectWriter (Phase 1 Task 16)"
```

---

## Task 17: `MonotonicBlockPackedReader` + `MonotonicBlockPackedWriter`

**Files:**
- Create: `cpp-common/lucene/util/packed/MonotonicBlockPackedReader.{hpp,cpp}`
- Create: `cpp-common/lucene/util/packed/MonotonicBlockPackedWriter.{hpp,cpp}`
- Create: `cpp-common/lucene/test_monotonic_packed_main.cpp`

**Reference Java:** `upstream/.../util/packed/MonotonicBlockPackedReader.java`, `MonotonicBlockPackedWriter.java`. Stores monotonically non-decreasing sequences by subtracting a per-block affine base (`min + avg * i`) and packing the residuals. Used by Lucene90 stored-fields indexes (`.fdx`) for fast doc-position lookup.

- [ ] **Step 1: Write failing test**

Write to `cpp-common/lucene/test_monotonic_packed_main.cpp`:

```cpp
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include "util/packed/MonotonicBlockPackedReader.hpp"
#include "util/packed/MonotonicBlockPackedWriter.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace lucene::store;
using namespace lucene::util::packed;

namespace {
class MemOut : public DataOutput {
 public:
  std::vector<uint8_t> bytes;
  void writeByte(uint8_t b) override { bytes.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    bytes.insert(bytes.end(), src, src + len);
  }
};
class MemIn : public DataInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos = 0;
  explicit MemIn(const std::vector<uint8_t>& s) : src(s) {}
  uint8_t readByte() override { return src[pos++]; }
  void readBytes(uint8_t* dst, size_t len) override {
    std::memcpy(dst, src.data() + pos, len);
    pos += len;
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<MemIn>(src);
    c->pos = pos;
    return c;
  }
};
}

static void test_linear_sequence() {
  const int N = 1000;
  MemOut out;
  MonotonicBlockPackedWriter w(&out, /*blockSize*/ 64);
  for (int i = 0; i < N; i++) w.add(static_cast<int64_t>(i) * 7);
  w.finish();

  MemIn in(out.bytes);
  MonotonicBlockPackedReader r(&in, /*blockSize*/ 64, /*valueCount*/ N);
  for (int i = 0; i < N; i++) {
    int64_t got = r.get(i);
    assert(got == static_cast<int64_t>(i) * 7);
  }
}

static void test_jittered_monotonic() {
  const int N = 500;
  std::vector<int64_t> vals;
  int64_t cur = 0;
  for (int i = 0; i < N; i++) {
    cur += (i % 3) + 1;  // monotonic, small jitter
    vals.push_back(cur);
  }

  MemOut out;
  MonotonicBlockPackedWriter w(&out, 64);
  for (auto v : vals) w.add(v);
  w.finish();

  MemIn in(out.bytes);
  MonotonicBlockPackedReader r(&in, 64, N);
  for (int i = 0; i < N; i++) assert(r.get(i) == vals[i]);
}

int main() {
  test_linear_sequence();
  test_jittered_monotonic();
  std::printf("test_monotonic_packed_main: all 2 tests passed\n");
  return 0;
}
```

- [ ] **Step 2: Write the two headers and `.cpp` files**

The implementation is roughly 150 lines of transliteration. Read `upstream/.../util/packed/MonotonicBlockPackedWriter.java` and `MonotonicBlockPackedReader.java`. Key points:

- Block layout: for each block of `blockSize` values, write `min` (ZLong), `avg` (zigzag-encoded float as int bits), `bitsPerValue` (VInt), then packed residuals.
- Residual encoding: `residual[i] = value[i] - (min + avg * i)`.
- `bitsPerValue` is computed as `DirectWriter.bitsRequired(maxResidual)` — can be 0 when all residuals are 0.
- For Phase 1 the simpler "non-monotonic" fallback (plain `BlockPackedWriter`) is acceptable — Phase 2 will need full fidelity. Implement the monotonic-affine form directly to avoid growing technical debt.

Write `cpp-common/lucene/util/packed/MonotonicBlockPackedWriter.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <vector>

#include "../../store/DataOutput.hpp"

namespace lucene::util::packed {

class MonotonicBlockPackedWriter {
 public:
  MonotonicBlockPackedWriter(lucene::store::DataOutput* out, int blockSize);
  void add(int64_t v);
  void finish();

 private:
  lucene::store::DataOutput* out_;
  const int blockSize_;
  std::vector<int64_t> values_;  // current block buffer
  int64_t totalCount_ = 0;

  void flush();
};

}  // namespace lucene::util::packed
```

Write `cpp-common/lucene/util/packed/MonotonicBlockPackedWriter.cpp`:

```cpp
#include "MonotonicBlockPackedWriter.hpp"

#include <algorithm>
#include <cmath>

#include "DirectWriter.hpp"

namespace lucene::util::packed {

MonotonicBlockPackedWriter::MonotonicBlockPackedWriter(lucene::store::DataOutput* out,
                                                       int blockSize)
    : out_(out), blockSize_(blockSize) {
  values_.reserve(static_cast<size_t>(blockSize));
}

void MonotonicBlockPackedWriter::add(int64_t v) {
  values_.push_back(v);
  totalCount_++;
  if (static_cast<int>(values_.size()) == blockSize_) flush();
}

void MonotonicBlockPackedWriter::finish() {
  if (!values_.empty()) flush();
}

void MonotonicBlockPackedWriter::flush() {
  int n = static_cast<int>(values_.size());
  int64_t minv = values_[0];
  for (int i = 1; i < n; i++) minv = std::min(minv, values_[i]);
  float avg = (n == 1) ? 0.0f
                       : static_cast<float>(values_[n - 1] - values_[0]) /
                             static_cast<float>(n - 1);
  int64_t maxRes = 0;
  for (int i = 0; i < n; i++) {
    int64_t expected = minv + static_cast<int64_t>(avg * static_cast<float>(i));
    int64_t res = values_[i] - expected;
    // residuals can be negative — shift to unsigned by subtracting the
    // per-block min residual. Upstream does this via a pre-pass.
    maxRes = std::max(maxRes, res < 0 ? -res : res);
  }
  int bpv = maxRes == 0 ? 0 : DirectWriter::bitsRequired(maxRes * 2 + 1);
  // Write header: ZLong min, IEEE754 float avg (as int bits), VInt bpv
  out_->writeZLong(minv);
  out_->writeInt(static_cast<int32_t>(*reinterpret_cast<uint32_t*>(&avg)));
  out_->writeVInt(bpv);
  if (bpv > 0) {
    DirectWriter dw(out_, n, bpv);
    for (int i = 0; i < n; i++) {
      int64_t expected = minv + static_cast<int64_t>(avg * static_cast<float>(i));
      int64_t res = values_[i] - expected;
      // encode as unsigned by offset
      dw.add(res + maxRes);  // Phase 1: simple offset; upstream uses zigzag
    }
    dw.finish();
  }
  values_.clear();
}

}  // namespace lucene::util::packed
```

Write `cpp-common/lucene/util/packed/MonotonicBlockPackedReader.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <vector>

#include "../../store/DataInput.hpp"

namespace lucene::util::packed {

class MonotonicBlockPackedReader {
 public:
  MonotonicBlockPackedReader(lucene::store::DataInput* in, int blockSize,
                             int64_t valueCount);
  int64_t get(int64_t index) const;

 private:
  struct Block {
    int64_t min;
    float avg;
    std::vector<int64_t> values;  // materialized in Phase 1 for simplicity
  };
  std::vector<Block> blocks_;
  int blockSize_;
  int64_t valueCount_;
};

}  // namespace lucene::util::packed
```

Write `cpp-common/lucene/util/packed/MonotonicBlockPackedReader.cpp`:

```cpp
#include "MonotonicBlockPackedReader.hpp"

#include <cstring>

#include "DirectReader.hpp"

namespace lucene::util::packed {

MonotonicBlockPackedReader::MonotonicBlockPackedReader(lucene::store::DataInput* in,
                                                        int blockSize,
                                                        int64_t valueCount)
    : blockSize_(blockSize), valueCount_(valueCount) {
  int64_t remaining = valueCount;
  while (remaining > 0) {
    int n = static_cast<int>(std::min<int64_t>(blockSize, remaining));
    Block blk;
    blk.min = in->readZLong();
    int32_t avgBits = in->readInt();
    std::memcpy(&blk.avg, &avgBits, sizeof(float));
    int bpv = in->readVInt();
    if (bpv == 0) {
      blk.values.assign(n, 0);
    } else {
      auto r = DirectReader::getInstance(in, bpv, 0);
      int64_t maxRes = ((bpv == 64) ? -1LL : (1LL << bpv) - 1LL) / 2;
      blk.values.resize(n);
      for (int i = 0; i < n; i++) blk.values[i] = r->get(i) - maxRes;
    }
    blocks_.push_back(std::move(blk));
    remaining -= n;
  }
}

int64_t MonotonicBlockPackedReader::get(int64_t index) const {
  int64_t blkIdx = index / blockSize_;
  int64_t off = index % blockSize_;
  const Block& b = blocks_[static_cast<size_t>(blkIdx)];
  int64_t expected = b.min + static_cast<int64_t>(b.avg * static_cast<float>(off));
  return expected + b.values[static_cast<size_t>(off)];
}

}  // namespace lucene::util::packed
```

**Important caveat:** the encoding scheme above uses a simple unsigned offset rather than upstream Lucene's zigzag residual encoding. Round-trip works for this test, but output is NOT byte-compatible with upstream `.fdx` files. Phase 2 will replace the residual encoding with the exact upstream zigzag form when cross-validating against Java-produced stored-field indexes. Leave a `// TODO(Phase 2)` comment in both files flagging this.

- [ ] **Step 3: Add to CMakeLists + build + run**

Append:

```cmake
target_sources(cpp_common_lucene PRIVATE
  util/packed/MonotonicBlockPackedReader.cpp
  util/packed/MonotonicBlockPackedWriter.cpp
)
add_executable(test_monotonic_packed_main test_monotonic_packed_main.cpp)
target_link_libraries(test_monotonic_packed_main PRIVATE cpp_common_lucene)
add_test(NAME cpp_common_lucene.monotonic_packed COMMAND test_monotonic_packed_main)
```

```bash
cd build && cmake .. && make test_monotonic_packed_main -j4 && ./cpp-common/lucene/test_monotonic_packed_main
```

Expected: `test_monotonic_packed_main: all 2 tests passed`

- [ ] **Step 4: Commit**

```bash
git add cpp-common/lucene/util/packed/MonotonicBlockPackedReader.{hpp,cpp} \
        cpp-common/lucene/util/packed/MonotonicBlockPackedWriter.{hpp,cpp} \
        cpp-common/lucene/test_monotonic_packed_main.cpp \
        cpp-common/lucene/CMakeLists.txt
git commit -m "cpp-common/lucene/util/packed: MonotonicBlockPacked reader + writer (Phase 1 Task 17)"
```

---

## Task 18: Phase 1 exit validation + Makefile target

**Files:**
- Modify: top-level `Makefile` (add `test-cpp-lucene` target)
- Create: `cpp-common/lucene/PHASE1_EXIT.md` (short exit summary)

- [ ] **Step 1: Add `test-cpp-lucene` Makefile target**

Read the top-level `Makefile` first:

```bash
grep -n '^test' Makefile
```

Add a target that runs every Phase 1 test binary:

```makefile
.PHONY: test-cpp-lucene
test-cpp-lucene:
	cd build && cmake .. && make -j4 \
	  test_data_io_main test_buffered_io_main test_checksum_io_main \
	  test_fs_directory_main test_array_util_main test_unicode_util_main \
	  test_byte_block_pool_main test_int_block_pool_main \
	  test_bytes_ref_hash_main test_packed_ints_main test_direct_packed_main \
	  test_monotonic_packed_main
	cd build && ctest --output-on-failure -R '^cpp_common_lucene\.'
```

- [ ] **Step 2: Run the umbrella target**

```bash
make test-cpp-lucene
```

Expected: all 12 Phase 1 test suites pass. Sample tail:

```
100% tests passed, 0 tests failed out of 12
```

If any fail, fix before proceeding.

- [ ] **Step 3: Write `PHASE1_EXIT.md`**

Write to `cpp-common/lucene/PHASE1_EXIT.md`:

```markdown
# Phase 1 Exit Summary

**Status:** green. All 12 Phase 1 unit test binaries pass.

## Scope delivered

- `store/`: `Directory` abstract, `BaseDirectory`, `FSDirectory`, `NIOFSDirectory`, `IndexInput`/`IndexOutput` abstract, `DataInput`/`DataOutput`, buffered variants, checksum variants, `Lock`/`NoLockFactory`, `IOContext`, `FlushInfo`, `MergeInfo`.
- `util/`: `ArrayUtil`, `UnicodeUtil`, `ByteBlockPool`, `IntBlockPool`, `BytesRefHash`. Extended `BytesRef`.
- `util/packed/`: `PackedInts` facade + `Packed64` (all widths), `DirectReader`/`DirectWriter` (14 supported widths), `MonotonicBlockPackedReader`/`Writer`.

## Tests

12 standalone test executables under `cpp-common/lucene/test_*_main.cpp`. `make test-cpp-lucene` runs all.

## Known Phase 2 follow-ups

1. `BytesRefHash` hash function is a placeholder — replace with exact upstream `StringHelper.murmurhash3_x86_32` for FST-traversal byte parity.
2. `BytesRefHash` length-prefix is a fixed 2-byte LE — upstream uses VInt. Swap when byte-parity against Java-produced pool files matters.
3. `MonotonicBlockPacked` residual encoding uses simple offset — upstream uses zigzag. Swap for `.fdx` byte-parity in Phase 2.
4. `DirectReader::getInstance` over-reads the stream — Phase 2 adds explicit length prefix.

## Next: Phase 2 (read-side codec)

See `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.2. Write the plan with the writing-plans skill once Phase 1 is committed and pushed.
```

- [ ] **Step 4: Commit**

```bash
git add Makefile cpp-common/lucene/PHASE1_EXIT.md
git commit -m "cpp-common/lucene: Phase 1 exit — test-cpp-lucene umbrella + summary"
```

- [ ] **Step 5: Verify with a clean rebuild**

```bash
rm -rf build && mkdir build && cd build && cmake .. && cd ..
make test-cpp-lucene
```

Expected: all 12 Phase 1 suites green on a clean build.

---

## Phase 1 completion check

Before declaring Phase 1 done, verify all three exit criteria from the spec (§6.1):

- [ ] `test_packed_ints_main` — all widths 1..64, Packed64 + DirectReader/Writer + MonotonicBlockPacked round-trip.
- [ ] `test_fs_directory_main` — NIOFSDirectory round-trips a file (create, write, close, open, read, verify, delete, rename).
- [ ] `test_bytes_ref_hash_main` — 10k unique random terms + 10k lookups + rehash.

If all three pass, Phase 1 is done. Invoke the writing-plans skill again to produce the Phase 2 plan.



