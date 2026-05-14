// Phase 2 Task 9: FST read-side smoke test.
//
// Full FST integration (building a real FST, traversing it end-to-end via
// findTargetArc, etc.) requires the FixtureBuilder infrastructure.
// TODO(Phase 2 Task 24): full integration via fixture walk.
//
// This file verifies:
//  1. BitTableUtil operations (isBitSet, countBits, countBitsUpTo, nextBitSet,
//     previousBitSet) against hand-computed bit patterns.
//  2. FSTStore / OnHeapFSTStore compile and round-trip bytes correctly.
//  3. OffHeapFSTStore compile.
//  4. FST::Arc default-constructs and copyFrom works.
//  5. FST class compiles and links (constructor not invoked here — requires a
//     real serialized FST byte-stream).

#include "util/fst/BitTableUtil.hpp"
#include "util/fst/ByteSequenceOutputs.hpp"
#include "util/fst/BytesStore.hpp"
#include "util/fst/ForwardBytesReader.hpp"
#include "util/fst/ReverseBytesReader.hpp"
#include "util/fst/OnHeapFSTStore.hpp"
#include "util/fst/OffHeapFSTStore.hpp"
#include "util/fst/FST.hpp"
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

using namespace lucene::util::fst;
using lucene::BytesRef;

// ---------------------------------------------------------------------------
// Minimal in-memory DataInput / DataOutput for tests
// ---------------------------------------------------------------------------

class VecOut : public lucene::store::DataOutput {
 public:
  std::vector<uint8_t> buf;
  void writeByte(uint8_t b) override { buf.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    buf.insert(buf.end(), src, src + len);
  }
};

class VecIn : public lucene::store::DataInput {
 public:
  const std::vector<uint8_t>& buf;
  size_t pos = 0;
  explicit VecIn(const std::vector<uint8_t>& b) : buf(b) {}
  uint8_t readByte() override { return buf[pos++]; }
  void readBytes(uint8_t* dst, size_t len) override {
    std::memcpy(dst, buf.data() + pos, len);
    pos += len;
  }
  void skipBytes(size_t n) override { pos += n; }
  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<VecIn>(buf);
    c->pos = pos;
    return c;
  }
};

// ---------------------------------------------------------------------------
// BitTableUtil tests
// ---------------------------------------------------------------------------

// Helper: build a ForwardBytesReader over a byte vector.
static ForwardBytesReader make_reader(const std::vector<uint8_t>& v) {
  return ForwardBytesReader(v);
}

static void test_btu_is_bit_set() {
  // Byte pattern: 0b00000001 = 1  → bit 0 set, rest clear.
  std::vector<uint8_t> bits = {0x01, 0x00};
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::isBitSet(0, r) == true);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::isBitSet(1, r) == false);
  }
  // Byte 0 = 0b10000000 = 0x80 → bit 7 set.
  {
    std::vector<uint8_t> b2 = {0x80};
    auto r = make_reader(b2);
    r.setPosition(0);
    assert(BitTableUtil::isBitSet(7, r) == true);
  }
  // Byte 0 = 0xFF → all bits set.
  {
    std::vector<uint8_t> b3 = {0xFF};
    auto r = make_reader(b3);
    r.setPosition(0);
    for (int i = 0; i < 8; ++i) {
      r.setPosition(0);
      assert(BitTableUtil::isBitSet(i, r) == true);
    }
  }
}

static void test_btu_count_bits() {
  // 3 bytes: 0xFF, 0x00, 0x0F → 8 + 0 + 4 = 12 bits set.
  std::vector<uint8_t> bits = {0xFF, 0x00, 0x0F};
  auto r = make_reader(bits);
  r.setPosition(0);
  int cnt = BitTableUtil::countBits(3, r);
  assert(cnt == 12);

  // Zero bytes → 0.
  std::vector<uint8_t> empty;
  auto r2 = make_reader(empty);
  r2.setPosition(0);
  assert(BitTableUtil::countBits(0, r2) == 0);
}

static void test_btu_count_bits_up_to() {
  // bits = 0b00001111 = 0x0F → bits 0-3 set, bits 4-7 clear.
  // countBitsUpTo(0) → 0 bits before bit 0.
  // countBitsUpTo(1) → 1 bit set before bit 1 (bit 0).
  // countBitsUpTo(4) → 4 bits set before bit 4 (bits 0,1,2,3).
  // countBitsUpTo(8) → 4 bits total.
  std::vector<uint8_t> bits = {0x0F};
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::countBitsUpTo(0, r) == 0);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::countBitsUpTo(1, r) == 1);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::countBitsUpTo(4, r) == 4);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::countBitsUpTo(8, r) == 4);
  }
}

static void test_btu_next_bit_set() {
  // bits = 0b00100011 = 0x23 → bits 0, 1, 5 set.
  // nextBitSet(-1) → 0
  // nextBitSet(0)  → 1
  // nextBitSet(1)  → 5
  // nextBitSet(5)  → -1 (no more in 1-byte table)
  std::vector<uint8_t> bits = {0x23};
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::nextBitSet(-1, 1, r) == 0);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::nextBitSet(0, 1, r) == 1);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::nextBitSet(1, 1, r) == 5);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::nextBitSet(5, 1, r) == -1);
  }
}

static void test_btu_previous_bit_set() {
  // bits = 0b00100011 = 0x23 → bits 0, 1, 5 set.
  // previousBitSet(0)  → -1 (no bits before bit 0)
  // previousBitSet(1)  → 0
  // previousBitSet(5)  → 1
  // previousBitSet(7)  → 5
  std::vector<uint8_t> bits = {0x23};
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::previousBitSet(0, r) == -1);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::previousBitSet(1, r) == 0);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::previousBitSet(5, r) == 1);
  }
  {
    auto r = make_reader(bits);
    r.setPosition(0);
    assert(BitTableUtil::previousBitSet(7, r) == 5);
  }
}

// ---------------------------------------------------------------------------
// OnHeapFSTStore round-trip
// ---------------------------------------------------------------------------

static void test_on_heap_fst_store_small() {
  // Write 8 bytes into a VecOut, then init an OnHeapFSTStore from VecIn.
  std::vector<uint8_t> payload = {1, 2, 3, 4, 5, 6, 7, 8};
  VecIn vin(payload);
  OnHeapFSTStore store(30);
  store.init(vin, 8);
  assert(store.size() == 8);

  // Read back via reverse reader.
  auto rdr = store.getReverseBytesReader();
  rdr->setPosition(7);  // last byte
  assert(rdr->readByte() == 8);
  rdr->setPosition(0);  // first byte
  assert(rdr->readByte() == 1);
}

static void test_on_heap_fst_store_large() {
  // Large store that forces BytesStore (> 1 << maxBlockBits).
  // Use maxBlockBits = 2 so threshold = 4 bytes.
  int maxBits = 2;
  std::vector<uint8_t> payload = {10, 20, 30, 40, 50};  // 5 bytes > 4
  VecIn vin(payload);
  OnHeapFSTStore store(maxBits);
  store.init(vin, 5);
  assert(store.size() == 5);

  auto rdr = store.getReverseBytesReader();
  rdr->setPosition(4);
  assert(rdr->readByte() == 50);
}

// ---------------------------------------------------------------------------
// OffHeapFSTStore smoke
// ---------------------------------------------------------------------------

static void test_off_heap_fst_store_smoke() {
  std::vector<uint8_t> payload = {100, 200};
  VecIn vin(payload);
  OffHeapFSTStore store;
  store.init(vin, 2);
  assert(store.size() == 2);
  auto rdr = store.getReverseBytesReader();
  rdr->setPosition(1);
  assert(rdr->readByte() == 200);
}

// ---------------------------------------------------------------------------
// FST::Arc construction and copyFrom
// ---------------------------------------------------------------------------

static void test_fst_arc_default() {
  FST::Arc arc;
  assert(arc.label == 0);
  assert(arc.bytesPerArc == 0);
  assert(arc.flags == 0);
  assert(!arc.isFinal());
  assert(!arc.isLast());
}

static void test_fst_arc_copy_from() {
  FST::Arc src;
  src.label         = 42;
  src.flags         = FST::BIT_LAST_ARC | FST::BIT_FINAL_ARC;
  src.bytesPerArc   = 7;
  src.numArcs       = 3;
  src.posArcsStart  = 99;
  src.firstLabel    = 10;
  src.bitTableStart = 55;
  src.presenceIndex = 2;

  FST::Arc dst;
  dst.copyFrom(src);
  assert(dst.label == 42);
  assert(dst.bytesPerArc == 7);
  assert(dst.numArcs == 3);
  assert(dst.isLast());
  assert(dst.isFinal());
  assert(dst.firstLabel == 10);
  assert(dst.bitTableStart == 55);
  assert(dst.presenceIndex == 2);
}

// ---------------------------------------------------------------------------
// FST constants
// ---------------------------------------------------------------------------

static void test_fst_constants() {
  assert(FST::BIT_FINAL_ARC            == 1);
  assert(FST::BIT_LAST_ARC             == 2);
  assert(FST::BIT_TARGET_NEXT          == 4);
  assert(FST::BIT_STOP_NODE            == 8);
  assert(FST::BIT_ARC_HAS_OUTPUT       == 16);
  assert(FST::BIT_ARC_HAS_FINAL_OUTPUT == 32);
  assert(FST::ARCS_FOR_BINARY_SEARCH   == static_cast<int8_t>(32));
  assert(FST::ARCS_FOR_DIRECT_ADDRESSING == static_cast<int8_t>(64));
  assert(FST::END_LABEL                == -1);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  // BitTableUtil
  test_btu_is_bit_set();
  test_btu_count_bits();
  test_btu_count_bits_up_to();
  test_btu_next_bit_set();
  test_btu_previous_bit_set();

  // FSTStore
  test_on_heap_fst_store_small();
  test_on_heap_fst_store_large();
  test_off_heap_fst_store_smoke();

  // FST::Arc
  test_fst_arc_default();
  test_fst_arc_copy_from();
  test_fst_constants();

  std::printf("test_fst_read_main: all 11 tests passed\n");
  // TODO(Phase 2 Task 24): full FST integration via FixtureBuilder
  return 0;
}
