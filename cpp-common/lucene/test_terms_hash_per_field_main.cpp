/**
 * Phase 5 Task 7 — TermsHash + TermsHashPerField + ByteSliceReader test.
 *
 * Test plan:
 *  1. Basic add(): newTerm / addTerm call counts.
 *  2. writeByte / ByteSliceReader round-trip (2 bytes).
 *  3. Slice-escalation: write FIRST_LEVEL_SIZE+1 bytes (forces allocSlice at
 *     level 0→1) and read back via ByteSliceReader, confirming continuity.
 *  4. writeVInt / readVInt round-trip across a slice boundary.
 */

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <cstring>
#include <utility>

#include "index/ByteSliceReader.hpp"
#include "index/FieldInvertState.hpp"
#include "index/FieldInfo.hpp"
#include "index/IndexOptions.hpp"
#include "index/ParallelPostingsArray.hpp"
#include "index/TermsHashPerField.hpp"
#include "util/ByteBlockPool.hpp"
#include "util/Counter.hpp"
#include "util/IntBlockPool.hpp"

// ---------------------------------------------------------------------------
// Minimal concrete ParallelPostingsArray for testing
// ---------------------------------------------------------------------------

class TestPostingsArray : public lucene::index::ParallelPostingsArray {
 public:
  explicit TestPostingsArray(int32_t sz) : ParallelPostingsArray(sz) {}

  int32_t bytesPerPosting() const override { return BYTES_PER_POSTING; }

  std::shared_ptr<ParallelPostingsArray> newInstance(int32_t newSize) override {
    return std::make_shared<TestPostingsArray>(newSize);
  }

  void copyTo(ParallelPostingsArray& to, int32_t numToCopy) override {
    ParallelPostingsArray::copyTo(to, numToCopy);
  }
};

// ---------------------------------------------------------------------------
// Minimal concrete TermsHashPerField for testing
// ---------------------------------------------------------------------------

class TestTermsHashPerField : public lucene::index::TermsHashPerField {
 public:
  int newTermCount = 0;
  int addTermCount = 0;
  int lastNewTermID = -1;
  int lastAddTermID = -1;

  TestTermsHashPerField(
      int32_t streamCount,
      std::shared_ptr<lucene::util::IntBlockPool>  intPool,
      std::shared_ptr<lucene::util::ByteBlockPool> bytePool,
      std::shared_ptr<lucene::util::ByteBlockPool> termBytePool,
      std::shared_ptr<lucene::util::Counter>       bytesUsed)
      : TermsHashPerField(streamCount, std::move(intPool), std::move(bytePool),
                          std::move(termBytePool), std::move(bytesUsed),
                          nullptr /*nextPerField*/,
                          "testField",
                          lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS) {}

 protected:
  void newTerm(int32_t termID, int32_t /*docID*/) override {
    newTermCount++;
    lastNewTermID = termID;
  }
  void addTerm(int32_t termID, int32_t /*docID*/) override {
    addTermCount++;
    lastAddTermID = termID;
  }
  void newPostingsArray() override {
    // Called when postingsArray_ is created or resized — nothing extra needed.
  }
  std::shared_ptr<lucene::index::ParallelPostingsArray>
  createPostingsArray(int32_t size) override {
    return std::make_shared<TestPostingsArray>(size);
  }
};

// ---------------------------------------------------------------------------
// Helper: make a BytesRef from a string literal
// ---------------------------------------------------------------------------

static lucene::BytesRef makeRef(const char* s) {
  lucene::BytesRef ref;
  ref.length = static_cast<int>(std::strlen(s));
  ref.bytes.assign(reinterpret_cast<const uint8_t*>(s),
                   reinterpret_cast<const uint8_t*>(s) + ref.length);
  ref.offset = 0;
  return ref;
}

// ---------------------------------------------------------------------------
// Helper: assert with message
// ---------------------------------------------------------------------------

#define CHECK(cond, msg)                                              \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
      return 1;                                                       \
    }                                                                 \
  } while (0)

// ---------------------------------------------------------------------------
// Helper: build the standard pool + field setup
// ---------------------------------------------------------------------------

static std::unique_ptr<TestTermsHashPerField> makeField(int32_t streamCount = 1) {
  auto intAlloc = std::make_shared<lucene::util::IntBlockPool::DirectAllocator>();
  auto byteAlloc = std::make_shared<lucene::util::ByteBlockPool::DirectAllocator>();

  auto intPool  = std::make_shared<lucene::util::IntBlockPool>(intAlloc);
  auto bytePool = std::make_shared<lucene::util::ByteBlockPool>(byteAlloc);
  auto counter  = lucene::util::Counter::newCounter();

  // termBytePool and bytePool are the same for simple single-field tests.
  return std::make_unique<TestTermsHashPerField>(
      streamCount, intPool, bytePool, bytePool, counter);
}

// ===========================================================================
// Test 1 — newTerm / addTerm call counts
// ===========================================================================

static int test_new_add_counts() {
  auto field = makeField(/*streamCount=*/1);

  // "foo" x3, "bar" x2
  auto foo = makeRef("foo");
  auto bar = makeRef("bar");

  int32_t id0 = field->add(foo, /*docID=*/0);
  int32_t id1 = field->add(foo, /*docID=*/0);
  int32_t id2 = field->add(foo, /*docID=*/0);
  int32_t id3 = field->add(bar, /*docID=*/0);
  int32_t id4 = field->add(bar, /*docID=*/0);

  CHECK(field->newTermCount == 2, "expected 2 newTerm calls (foo + bar)");
  CHECK(field->addTermCount == 3, "expected 3 addTerm calls (foo x2 + bar x1)");
  CHECK(id1 == id0, "repeated foo should return same termID");
  CHECK(id2 == id0, "repeated foo should return same termID");
  CHECK(id4 == id3, "repeated bar should return same termID");
  CHECK(id0 != id3, "foo and bar should have different termIDs");
  (void)id1; (void)id2; (void)id4;

  std::printf("test_new_add_counts: PASS\n");
  return 0;
}

// ===========================================================================
// Test 2 — writeByte round-trip within a single slice (no escalation)
// ===========================================================================

static int test_write_byte_roundtrip() {
  auto field = makeField(/*streamCount=*/1);

  auto foo = makeRef("foo");
  int32_t termID = field->add(foo, /*docID=*/0);

  field->writeByte(0, 0xAA);
  field->writeByte(0, 0xBB);

  // Snapshot the end address BEFORE finish() resets any state.
  // The end address is the current value in termStreamAddressBuffer[stream].
  // We capture it via the postingsArray's addressOffset to locate the int slot.
  const auto* pa = field->postingsArray_.get();
  int32_t intAddr = pa->addressOffset[termID];

  // Access the intPool through the field (it's a protected member; access via
  // an accessor we add in TermsHashPerField, or just cast the pool reference).
  // For the test we use the public intPool accessor through the raw field.
  // Simplest: re-read via initReader.
  lucene::index::ByteSliceReader reader;
  field->initReader(reader, termID, /*stream=*/0);

  CHECK(!reader.eof(), "reader should not be empty after writing 2 bytes");
  uint8_t b0 = reader.readByte();
  CHECK(!reader.eof(), "after first byte reader should not be eof");
  uint8_t b1 = reader.readByte();
  CHECK(reader.eof(), "after reading 2 bytes reader should be eof");

  CHECK(b0 == 0xAA, "first byte mismatch");
  CHECK(b1 == 0xBB, "second byte mismatch");

  (void)intAddr;
  std::printf("test_write_byte_roundtrip: PASS\n");
  return 0;
}

// ===========================================================================
// Test 3 — slice-escalation: write > FIRST_LEVEL_SIZE bytes to force level 0→1
// ===========================================================================

static int test_slice_escalation() {
  // FIRST_LEVEL_SIZE = 5 bytes.  A level-0 slice holds 5 bytes total:
  //   bytes[0..3]: data (4 usable data bytes before the last sentinel byte)
  //   byte[4]: end-of-slice sentinel
  // So after 4 data bytes, writing the 5th hits the sentinel and triggers allocSlice.
  // Actually: FIRST_LEVEL_SIZE=5 means 5 bytes allocated; last byte is sentinel.
  // Usable data in level 0 = FIRST_LEVEL_SIZE - 1 = 4 bytes.
  // Level 1 has LEVEL_SIZE_ARRAY[1]=14 bytes, 13 usable.

  static constexpr int N = 10;  // 10 bytes: crosses level 0→1 boundary

  auto field = makeField(/*streamCount=*/1);
  auto term  = makeRef("testterm");
  int32_t termID = field->add(term, 0);

  uint8_t src[N];
  for (int i = 0; i < N; i++) src[i] = static_cast<uint8_t>(i + 1);

  for (int i = 0; i < N; i++) {
    field->writeByte(0, src[i]);
  }

  lucene::index::ByteSliceReader reader;
  field->initReader(reader, termID, 0);

  for (int i = 0; i < N; i++) {
    CHECK(!reader.eof(), "premature eof during slice escalation test");
    uint8_t b = reader.readByte();
    CHECK(b == src[i], "byte mismatch during slice escalation test");
  }
  CHECK(reader.eof(), "reader should be eof after reading all bytes");

  std::printf("test_slice_escalation (N=%d): PASS\n", N);
  return 0;
}

// ===========================================================================
// Test 4 — writeVInt round-trip
// ===========================================================================

static int test_write_vint() {
  auto field = makeField(/*streamCount=*/1);
  auto term  = makeRef("vint_term");
  int32_t termID = field->add(term, 0);

  // Write several VInts: small, medium, large.
  field->writeVInt(0, 0);
  field->writeVInt(0, 1);
  field->writeVInt(0, 127);
  field->writeVInt(0, 128);
  field->writeVInt(0, 300);
  field->writeVInt(0, 16383);
  field->writeVInt(0, 16384);

  lucene::index::ByteSliceReader reader;
  field->initReader(reader, termID, 0);

  CHECK(reader.readVInt() == 0,     "vint 0 mismatch");
  CHECK(reader.readVInt() == 1,     "vint 1 mismatch");
  CHECK(reader.readVInt() == 127,   "vint 127 mismatch");
  CHECK(reader.readVInt() == 128,   "vint 128 mismatch");
  CHECK(reader.readVInt() == 300,   "vint 300 mismatch");
  CHECK(reader.readVInt() == 16383, "vint 16383 mismatch");
  CHECK(reader.readVInt() == 16384, "vint 16384 mismatch");
  CHECK(reader.eof(), "reader should be eof after reading all vints");

  std::printf("test_write_vint: PASS\n");
  return 0;
}

// ===========================================================================
// Test 5 — FIRST_LEVEL_SIZE constant check
// ===========================================================================

static int test_constants() {
  using BBP = lucene::util::ByteBlockPool;
  CHECK(BBP::FIRST_LEVEL_SIZE == BBP::LEVEL_SIZE_ARRAY[0],
        "FIRST_LEVEL_SIZE must equal LEVEL_SIZE_ARRAY[0]");
  CHECK(BBP::FIRST_LEVEL_SIZE == 5, "FIRST_LEVEL_SIZE should be 5");
  CHECK(BBP::LEVEL_SIZE_ARRAY[1] == 14, "level 1 size should be 14");
  CHECK(BBP::NEXT_LEVEL_ARRAY[0] == 1, "level 0 -> level 1");
  CHECK(BBP::NEXT_LEVEL_ARRAY[9] == 9, "level 9 stays at level 9");
  std::printf("test_constants: PASS\n");
  return 0;
}

// ===========================================================================
// main
// ===========================================================================

int main() {
  int rc = 0;
  rc |= test_constants();
  rc |= test_new_add_counts();
  rc |= test_write_byte_roundtrip();
  rc |= test_slice_escalation();
  rc |= test_write_vint();

  if (rc == 0) {
    std::printf("ALL TESTS PASSED\n");
  } else {
    std::printf("SOME TESTS FAILED\n");
  }
  return rc;
}
