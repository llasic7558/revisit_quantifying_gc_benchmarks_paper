// Smoke test for Phase 2 Task 23:
// Lucene90CompressingStoredFieldsReader + StoredFieldsInts + FieldsIndexReader.
//
// Verifies:
//  1. All constant values match Java source.
//  2. StoredFieldsInts::readInts decodes bpv=0 correctly.
//  3. DirectMonotonicReader binary-search works on a trivial sequence.
//
// TODO(Phase 2 Task 24): full integration test via fixture walk (real .fdt files).

#include <cassert>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include <utility>

#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsReader.hpp"
#include "codecs/lucene90/compressing/StoredFieldsInts.hpp"
#include "store/ByteArrayDataInput.hpp"
#include "util/packed/DirectMonotonicReader.hpp"

// Minimal RandomAccessInput backed by a vector
class VecRandomAccess : public lucene::store::RandomAccessInput {
 public:
  explicit VecRandomAccess(std::vector<uint8_t> d) : data_(std::move(d)) {}
  int8_t  readByte (int64_t p) override { return static_cast<int8_t>(data_.at(p)); }
  int16_t readShort(int64_t p) override {
    return static_cast<int16_t>(
        (static_cast<uint16_t>(static_cast<uint8_t>(data_[p])) << 8) |
         static_cast<uint8_t>(data_[p+1]));
  }
  int32_t readInt (int64_t p) override {
    return static_cast<int32_t>(
        (static_cast<uint32_t>(static_cast<uint8_t>(data_[p  ])) << 24) |
        (static_cast<uint32_t>(static_cast<uint8_t>(data_[p+1])) << 16) |
        (static_cast<uint32_t>(static_cast<uint8_t>(data_[p+2])) <<  8) |
         static_cast<uint32_t>(static_cast<uint8_t>(data_[p+3])));
  }
  int64_t readLong(int64_t p) override {
    return (static_cast<int64_t>(static_cast<uint32_t>(readInt(p))) << 32) |
            static_cast<int64_t>(static_cast<uint32_t>(readInt(p+4)));
  }
  int64_t length() const override { return static_cast<int64_t>(data_.size()); }
 private:
  std::vector<uint8_t> data_;
};

// -------------------------------------------------------------------------
// Test 1: constants match Java source
// -------------------------------------------------------------------------
static void test_constants() {
  using R = lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsReader;
  assert(R::STRING         == 0x00);
  assert(R::BYTE_ARR       == 0x01);
  assert(R::NUMERIC_INT    == 0x02);
  assert(R::NUMERIC_FLOAT  == 0x03);
  assert(R::NUMERIC_LONG   == 0x04);
  assert(R::NUMERIC_DOUBLE == 0x05);
  assert(R::TYPE_BITS      == 3);
  assert(R::TYPE_MASK      == 0x07);
  assert(R::VERSION_START  == 1);
  assert(R::SECOND         == 1000LL);
  assert(R::HOUR           == 3600LL * 1000LL);
  assert(R::DAY            == 24LL * 3600LL * 1000LL);
  assert(R::SECOND_ENCODING == 0x40);
  assert(R::HOUR_ENCODING   == 0x80);
  assert(R::DAY_ENCODING    == 0xC0);
}

// -------------------------------------------------------------------------
// Test 2: StoredFieldsInts bpv=0 (all-equal)
// -------------------------------------------------------------------------
static void test_stored_fields_ints_equal() {
  // Encode: bpv=0, then VInt(42)
  std::vector<uint8_t> enc;
  enc.push_back(0x00);         // bpv = 0
  enc.push_back(0x2A);         // VInt(42)

  lucene::store::ByteArrayDataInput in(enc.data(), 0, static_cast<int>(enc.size()));
  std::vector<int64_t> vals(5, 0);
  lucene::codecs::lucene90::compressing::StoredFieldsInts::readInts(in, 5, vals, 0);

  for (int i = 0; i < 5; ++i) {
    assert(vals[i] == 42);
  }
}

// -------------------------------------------------------------------------
// Test 3: StoredFieldsInts bpv=8 (single-byte values, partial block)
// -------------------------------------------------------------------------
static void test_stored_fields_ints_bpv8() {
  // 3 values: 10, 20, 30 — partial block (< 128), so written as individual bytes
  std::vector<uint8_t> enc;
  enc.push_back(8);   // bpv = 8
  enc.push_back(10);
  enc.push_back(20);
  enc.push_back(30);

  lucene::store::ByteArrayDataInput in(enc.data(), 0, static_cast<int>(enc.size()));
  std::vector<int64_t> vals(3, 0);
  lucene::codecs::lucene90::compressing::StoredFieldsInts::readInts(in, 3, vals, 0);

  assert(vals[0] == 10);
  assert(vals[1] == 20);
  assert(vals[2] == 30);
}

// -------------------------------------------------------------------------
// Test 4: DirectMonotonicReader — trivial monotonic sequence
// -------------------------------------------------------------------------
static void test_direct_monotonic_reader() {
  // Construct a Meta manually: 1 block, blockShift=7 (128 values/block),
  // numValues=4, all values = {0, 1, 2, 3} encoded with bpv=2.
  // min=0, avg=1.0, bpv=2, all residuals=0.
  // We don't need a real data slice since bpv=0 works directly.

  lucene::util::packed::DirectMonotonicReader::Meta meta;
  meta.blockShift = 7;
  meta.numBlocks  = 1;
  meta.mins    = {0};
  meta.avgs    = {1.0f};
  meta.offsets = {0};
  meta.bpvs    = {0};  // bpv=0 means all residuals are 0

  auto dataVec = std::make_shared<VecRandomAccess>(std::vector<uint8_t>{});
  auto reader  = lucene::util::packed::DirectMonotonicReader::getInstance(meta, dataVec);

  // get(i) = min + avg*i + residual = 0 + 1.0*i + 0 = i
  for (int i = 0; i < 4; ++i) {
    assert(reader.get(i) == i);
  }

  // binarySearch
  int64_t idx = reader.binarySearch(0, 4, 2);
  assert(idx == 2);

  // Not found
  int64_t notFound = reader.binarySearch(0, 4, 10);
  assert(notFound < 0);
}

// -------------------------------------------------------------------------
// Main
// -------------------------------------------------------------------------
int main() {
  test_constants();
  test_stored_fields_ints_equal();
  test_stored_fields_ints_bpv8();
  test_direct_monotonic_reader();
  return 0;
}
