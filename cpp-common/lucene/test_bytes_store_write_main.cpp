#include "util/fst/BytesStore.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

int main() {
  using namespace lucene::util::fst;

  // Test 1: sequential write+read across multiple blocks
  BytesStore bs(/*blockBits=*/3);  // 8-byte blocks
  for (int i = 0; i < 100; ++i) bs.writeByte(static_cast<uint8_t>(i & 0xff));
  bs.finish();
  assert(bs.getPosition() == 100);

  auto rd = bs.getForwardReader();
  for (int i = 0; i < 100; ++i) {
    uint8_t b = rd->readByte();
    assert(b == static_cast<uint8_t>(i & 0xff));
  }

  // Test 2: writeBytes (bulk) + readBytes (bulk)
  BytesStore bs2(/*blockBits=*/4);  // 16-byte blocks
  std::vector<uint8_t> src(50);
  for (int i = 0; i < 50; ++i) src[i] = static_cast<uint8_t>(i * 3);
  // C++ API: writeBytes(const uint8_t* src, size_t len) — no offset param; use ptr arithmetic
  bs2.writeBytes(src.data(), 50);
  assert(bs2.getPosition() == 50);

  auto rd2 = bs2.getForwardReader();
  std::vector<uint8_t> dst(50);
  rd2->readBytes(dst.data(), 50);
  for (int i = 0; i < 50; ++i) assert(dst[i] == src[i]);

  // Test 3: random-access writeByte (backpatch).
  // Write 32 bytes of zeros; backpatch byte 5 to 0xAB; read back.
  BytesStore bs3(/*blockBits=*/4);
  for (int i = 0; i < 32; ++i) bs3.writeByte(0);
  bs3.writeByte(/*pos=*/static_cast<int64_t>(5), static_cast<uint8_t>(0xAB));
  bs3.finish();
  auto rd3 = bs3.getForwardReader();
  for (int i = 0; i < 32; ++i) {
    uint8_t got3 = rd3->readByte();
    if (i == 5) assert(got3 == 0xAB);
    else assert(got3 == 0);
  }

  // Test 4: writeInt at position (random). Also writes past block boundary.
  // blockBits=3 → 8-byte blocks; writeInt at pos=6 spans bytes 6,7,8,9 — crosses block boundary.
  BytesStore bs4(/*blockBits=*/3);
  for (int i = 0; i < 16; ++i) bs4.writeByte(0xFF);
  bs4.writeInt(/*pos=*/static_cast<int64_t>(6), static_cast<int32_t>(0x12345678));
  bs4.finish();
  auto rd4 = bs4.getForwardReader();
  std::vector<uint8_t> got(16);
  rd4->readBytes(got.data(), 16);
  // Java BytesStore::writeInt writes big-endian (shift starts at 24).
  // Bytes 6,7,8,9 should be 0x12, 0x34, 0x56, 0x78.
  assert(got[6] == 0x12);
  assert(got[7] == 0x34);
  assert(got[8] == 0x56);
  assert(got[9] == 0x78);
  // All other bytes remain 0xFF.
  for (int i = 0; i < 16; ++i) {
    if (i < 6 || i > 9) assert(got[i] == 0xFF);
  }

  // Test 5: reverse(srcPos, destPos)
  // Write 0..9, reverse [3..7], verify result is 0,1,2,7,6,5,4,3,8,9
  BytesStore bs5(/*blockBits=*/4);
  for (int i = 0; i < 10; ++i) bs5.writeByte(static_cast<uint8_t>(i));
  bs5.reverse(3, 7);
  bs5.finish();
  auto rd5 = bs5.getForwardReader();
  std::vector<uint8_t> rev(10);
  rd5->readBytes(rev.data(), 10);
  const uint8_t expected[] = {0, 1, 2, 7, 6, 5, 4, 3, 8, 9};
  for (int i = 0; i < 10; ++i) assert(rev[i] == expected[i]);

  // Test 6: truncate
  BytesStore bs6(/*blockBits=*/3);
  for (int i = 0; i < 30; ++i) bs6.writeByte(static_cast<uint8_t>(i));
  bs6.truncate(15);
  assert(bs6.getPosition() == 15);

  std::printf("test_bytes_store_write_main: 6 tests passed\n");
  return 0;
}
