// This file has been automatically generated and ported to C++, DO NOT EDIT
// Ported from Lucene 9.7.0 ForUtil.java (Phase 2 Task 11)
// TODO(Phase 4): port Python generator gen_ForUtil.py for regeneration if needed.

#include "ForUtil.hpp"

#include <cassert>
#include <cstring>

namespace lucene::codecs::lucene90 {

// =============================================================================
// Static mask tables
// =============================================================================

// These are computed at first use via the constructor.

// Expanded masks: packed into 64-bit words covering all sub-word lanes.
// mask8(bpv)  = expandMask8(  (1<<bpv)-1 )  — fills 8 lanes of 8 bits
// mask16(bpv) = expandMask16( (1<<bpv)-1 )  — fills 4 lanes of 16 bits
// mask32(bpv) = expandMask32( (1<<bpv)-1 )  — fills 2 lanes of 32 bits

// Named constants matching Java MASK8_N, MASK16_N, MASK32_N static finals.
// We pre-compute them as static constexpr values matching the Java.

static int64_t s_expandMask32(int64_t m) { return m | (m << 32); }
static int64_t s_expandMask16(int64_t m) { return s_expandMask32(m | (m << 16)); }
static int64_t s_expandMask8(int64_t m)  { return s_expandMask16(m | (m << 8)); }
static int64_t s_mask32(int bpv) { return s_expandMask32((INT64_C(1) << bpv) - 1); }
static int64_t s_mask16(int bpv) { return s_expandMask16((INT64_C(1) << bpv) - 1); }
static int64_t s_mask8(int bpv)  { return s_expandMask8( (INT64_C(1) << bpv) - 1); }

// Pre-computed mask arrays (indices 0..N-1) matching Java static blocks.
static const int64_t MASKS8[8] = {
  s_mask8(0), s_mask8(1), s_mask8(2), s_mask8(3),
  s_mask8(4), s_mask8(5), s_mask8(6), s_mask8(7),
};
static const int64_t MASKS16[16] = {
  s_mask16(0),  s_mask16(1),  s_mask16(2),  s_mask16(3),
  s_mask16(4),  s_mask16(5),  s_mask16(6),  s_mask16(7),
  s_mask16(8),  s_mask16(9),  s_mask16(10), s_mask16(11),
  s_mask16(12), s_mask16(13), s_mask16(14), s_mask16(15),
};
static const int64_t MASKS32[32] = {
  s_mask32(0),  s_mask32(1),  s_mask32(2),  s_mask32(3),
  s_mask32(4),  s_mask32(5),  s_mask32(6),  s_mask32(7),
  s_mask32(8),  s_mask32(9),  s_mask32(10), s_mask32(11),
  s_mask32(12), s_mask32(13), s_mask32(14), s_mask32(15),
  s_mask32(16), s_mask32(17), s_mask32(18), s_mask32(19),
  s_mask32(20), s_mask32(21), s_mask32(22), s_mask32(23),
  s_mask32(24), s_mask32(25), s_mask32(26), s_mask32(27),
  s_mask32(28), s_mask32(29), s_mask32(30), s_mask32(31),
};

// Named constants (matching Java final longs) for bpvs used in decode methods.
static const int64_t MASK8_1  = MASKS8[1];
static const int64_t MASK8_2  = MASKS8[2];
static const int64_t MASK8_3  = MASKS8[3];
static const int64_t MASK8_4  = MASKS8[4];
static const int64_t MASK8_5  = MASKS8[5];
static const int64_t MASK8_6  = MASKS8[6];
static const int64_t MASK8_7  = MASKS8[7];
static const int64_t MASK16_1  = MASKS16[1];
static const int64_t MASK16_2  = MASKS16[2];
static const int64_t MASK16_3  = MASKS16[3];
static const int64_t MASK16_4  = MASKS16[4];
static const int64_t MASK16_5  = MASKS16[5];
static const int64_t MASK16_6  = MASKS16[6];
static const int64_t MASK16_7  = MASKS16[7];
static const int64_t MASK16_9  = MASKS16[9];
static const int64_t MASK16_10 = MASKS16[10];
static const int64_t MASK16_11 = MASKS16[11];
static const int64_t MASK16_12 = MASKS16[12];
static const int64_t MASK16_13 = MASKS16[13];
static const int64_t MASK16_14 = MASKS16[14];
static const int64_t MASK16_15 = MASKS16[15];
static const int64_t MASK32_1  = MASKS32[1];
static const int64_t MASK32_2  = MASKS32[2];
static const int64_t MASK32_3  = MASKS32[3];
static const int64_t MASK32_4  = MASKS32[4];
static const int64_t MASK32_5  = MASKS32[5];
static const int64_t MASK32_6  = MASKS32[6];
static const int64_t MASK32_7  = MASKS32[7];
static const int64_t MASK32_8  = MASKS32[8];
static const int64_t MASK32_9  = MASKS32[9];
static const int64_t MASK32_10 = MASKS32[10];
static const int64_t MASK32_11 = MASKS32[11];
static const int64_t MASK32_12 = MASKS32[12];
static const int64_t MASK32_13 = MASKS32[13];
static const int64_t MASK32_14 = MASKS32[14];
static const int64_t MASK32_15 = MASKS32[15];
static const int64_t MASK32_17 = MASKS32[17];
static const int64_t MASK32_18 = MASKS32[18];
static const int64_t MASK32_19 = MASKS32[19];
static const int64_t MASK32_20 = MASKS32[20];
static const int64_t MASK32_21 = MASKS32[21];
static const int64_t MASK32_22 = MASKS32[22];
static const int64_t MASK32_23 = MASKS32[23];
static const int64_t MASK32_24 = MASKS32[24];

// =============================================================================
// Constructor
// =============================================================================

ForUtil::ForUtil() {
  std::memset(tmp_, 0, sizeof(tmp_));
}

// =============================================================================
// Member function stubs / helpers
// =============================================================================

int64_t ForUtil::expandMask32(int64_t m) { return s_expandMask32(m); }
int64_t ForUtil::expandMask16(int64_t m) { return s_expandMask16(m); }
int64_t ForUtil::expandMask8(int64_t m)  { return s_expandMask8(m); }
int64_t ForUtil::mask32(int bpv) { return s_mask32(bpv); }
int64_t ForUtil::mask16(int bpv) { return s_mask16(bpv); }
int64_t ForUtil::mask8(int bpv)  { return s_mask8(bpv); }

// =============================================================================
// Expand / collapse helpers (match Java static methods exactly)
// =============================================================================

void ForUtil::expand8(int64_t* arr) {
  for (int i = 0; i < 16; ++i) {
    int64_t l = arr[i];
    arr[i]       = (l >> 56) & INT64_C(0xFF);
    arr[16 + i]  = (l >> 48) & INT64_C(0xFF);
    arr[32 + i]  = (l >> 40) & INT64_C(0xFF);
    arr[48 + i]  = (l >> 32) & INT64_C(0xFF);
    arr[64 + i]  = (l >> 24) & INT64_C(0xFF);
    arr[80 + i]  = (l >> 16) & INT64_C(0xFF);
    arr[96 + i]  = (l >>  8) & INT64_C(0xFF);
    arr[112 + i] = l         & INT64_C(0xFF);
  }
}

void ForUtil::expand8To32(int64_t* arr) {
  for (int i = 0; i < 16; ++i) {
    int64_t l = arr[i];
    arr[i]      = (l >> 24) & INT64_C(0x000000FF000000FF);
    arr[16 + i] = (l >> 16) & INT64_C(0x000000FF000000FF);
    arr[32 + i] = (l >>  8) & INT64_C(0x000000FF000000FF);
    arr[48 + i] = l         & INT64_C(0x000000FF000000FF);
  }
}

void ForUtil::collapse8(int64_t* arr) {
  for (int i = 0; i < 16; ++i) {
    arr[i] = (arr[i]       << 56)
           | (arr[16 + i]  << 48)
           | (arr[32 + i]  << 40)
           | (arr[48 + i]  << 32)
           | (arr[64 + i]  << 24)
           | (arr[80 + i]  << 16)
           | (arr[96 + i]  <<  8)
           |  arr[112 + i];
  }
}

void ForUtil::expand16(int64_t* arr) {
  for (int i = 0; i < 32; ++i) {
    int64_t l = arr[i];
    arr[i]      = (l >> 48) & INT64_C(0xFFFF);
    arr[32 + i] = (l >> 32) & INT64_C(0xFFFF);
    arr[64 + i] = (l >> 16) & INT64_C(0xFFFF);
    arr[96 + i] = l         & INT64_C(0xFFFF);
  }
}

void ForUtil::expand16To32(int64_t* arr) {
  for (int i = 0; i < 32; ++i) {
    int64_t l = arr[i];
    arr[i]      = (l >> 16) & INT64_C(0x0000FFFF0000FFFF);
    arr[32 + i] = l         & INT64_C(0x0000FFFF0000FFFF);
  }
}

void ForUtil::collapse16(int64_t* arr) {
  for (int i = 0; i < 32; ++i) {
    arr[i] = (arr[i] << 48) | (arr[32 + i] << 32) | (arr[64 + i] << 16) | arr[96 + i];
  }
}

void ForUtil::expand32(int64_t* arr) {
  for (int i = 0; i < 64; ++i) {
    int64_t l = arr[i];
    // Java: l >>> 32 — unsigned right shift; in C++ we use static_cast to uint64_t
    arr[i]      = static_cast<int64_t>(static_cast<uint64_t>(l) >> 32);
    arr[64 + i] = l & INT64_C(0xFFFFFFFF);
  }
}

void ForUtil::collapse32(int64_t* arr) {
  for (int i = 0; i < 64; ++i) {
    arr[i] = (arr[i] << 32) | arr[64 + i];
  }
}

// =============================================================================
// shiftLongs — SIMD-friendly pattern
// =============================================================================

void ForUtil::shiftLongs(const int64_t* a, int count, int64_t* b, int bi, int shift,
                         int64_t mask) {
  for (int i = 0; i < count; ++i) {
    // Java uses >>> (unsigned right shift); replicate by casting to uint64_t.
    b[bi + i] = static_cast<int64_t>(static_cast<uint64_t>(a[i]) >> shift) & mask;
  }
}

// =============================================================================
// decodeSlow — generic bpv (Java default: case bpv > 24)
// =============================================================================

void ForUtil::decodeSlow(int bitsPerValue, lucene::store::DataInput& in, int64_t* tmp,
                         int64_t* longs) {
  const int numLongs = bitsPerValue << 1;
  in.readLongs(tmp, 0, numLongs);
  const int64_t mask = MASKS32[bitsPerValue];
  int longsIdx = 0;
  int shift = 32 - bitsPerValue;
  for (; shift >= 0; shift -= bitsPerValue) {
    shiftLongs(tmp, numLongs, longs, longsIdx, shift, mask);
    longsIdx += numLongs;
  }
  const int remainingBitsPerLong = shift + bitsPerValue;
  const int64_t mask32Remaining = MASKS32[remainingBitsPerLong];
  int tmpIdx = 0;
  int remainingBits = remainingBitsPerLong;
  for (; longsIdx < BLOCK_SIZE / 2; ++longsIdx) {
    int b = bitsPerValue - remainingBits;
    int64_t l = (tmp[tmpIdx++] & MASKS32[remainingBits]) << b;
    while (b >= remainingBitsPerLong) {
      b -= remainingBitsPerLong;
      l |= (tmp[tmpIdx++] & mask32Remaining) << b;
    }
    if (b > 0) {
      l |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx]) >>
                                 (remainingBitsPerLong - b)) &
           MASKS32[b];
      remainingBits = remainingBitsPerLong - b;
    } else {
      remainingBits = remainingBitsPerLong;
    }
    longs[longsIdx] = l;
  }
}

// =============================================================================
// numBytes
// =============================================================================

int ForUtil::numBytes(int bitsPerValue) const {
  return bitsPerValue << (BLOCK_SIZE_LOG2 - 3);
}

// =============================================================================
// encode (stub — Phase 2 read-side only)
// =============================================================================

void ForUtil::encode(const int64_t* longs, int bitsPerValue, lucene::store::DataOutput& out) {
  // TODO(Phase 4): port full encoder from Java ForUtil.encode() if needed.
  // For now copy longs array into a mutable buffer, run collapse, then pack.
  int64_t buf[BLOCK_SIZE];
  std::memcpy(buf, longs, sizeof(int64_t) * BLOCK_SIZE);

  int nextPrimitive;
  int numLongs;
  if (bitsPerValue <= 8) {
    nextPrimitive = 8;
    numLongs = BLOCK_SIZE / 8;
    collapse8(buf);
  } else if (bitsPerValue <= 16) {
    nextPrimitive = 16;
    numLongs = BLOCK_SIZE / 4;
    collapse16(buf);
  } else {
    nextPrimitive = 32;
    numLongs = BLOCK_SIZE / 2;
    collapse32(buf);
  }

  const int numLongsPerShift = bitsPerValue * 2;
  int idx = 0;
  int shift = nextPrimitive - bitsPerValue;
  for (int i = 0; i < numLongsPerShift; ++i) {
    tmp_[i] = buf[idx++] << shift;
  }
  for (shift = shift - bitsPerValue; shift >= 0; shift -= bitsPerValue) {
    for (int i = 0; i < numLongsPerShift; ++i) {
      tmp_[i] |= buf[idx++] << shift;
    }
  }

  const int remainingBitsPerLong = shift + bitsPerValue;
  int64_t maskRemainingBitsPerLong;
  if (nextPrimitive == 8) {
    maskRemainingBitsPerLong = MASKS8[remainingBitsPerLong];
  } else if (nextPrimitive == 16) {
    maskRemainingBitsPerLong = MASKS16[remainingBitsPerLong];
  } else {
    maskRemainingBitsPerLong = MASKS32[remainingBitsPerLong];
  }

  int tmpIdx = 0;
  int remainingBitsPerValue = bitsPerValue;
  while (idx < numLongs) {
    if (remainingBitsPerValue >= remainingBitsPerLong) {
      remainingBitsPerValue -= remainingBitsPerLong;
      tmp_[tmpIdx++] |= static_cast<int64_t>(static_cast<uint64_t>(buf[idx]) >>
                                              remainingBitsPerValue) &
                        maskRemainingBitsPerLong;
      if (remainingBitsPerValue == 0) {
        idx++;
        remainingBitsPerValue = bitsPerValue;
      }
    } else {
      int64_t mask1, mask2;
      if (nextPrimitive == 8) {
        mask1 = MASKS8[remainingBitsPerValue];
        mask2 = MASKS8[remainingBitsPerLong - remainingBitsPerValue];
      } else if (nextPrimitive == 16) {
        mask1 = MASKS16[remainingBitsPerValue];
        mask2 = MASKS16[remainingBitsPerLong - remainingBitsPerValue];
      } else {
        mask1 = MASKS32[remainingBitsPerValue];
        mask2 = MASKS32[remainingBitsPerLong - remainingBitsPerValue];
      }
      tmp_[tmpIdx] |= (buf[idx++] & mask1) << (remainingBitsPerLong - remainingBitsPerValue);
      remainingBitsPerValue = bitsPerValue - remainingBitsPerLong + remainingBitsPerValue;
      tmp_[tmpIdx++] |=
          static_cast<int64_t>(static_cast<uint64_t>(buf[idx]) >> remainingBitsPerValue) & mask2;
    }
  }

  for (int i = 0; i < numLongsPerShift; ++i) {
    out.writeLong(tmp_[i]);
  }
}

// =============================================================================
// decode — dispatcher
// =============================================================================

void ForUtil::decode(int bitsPerValue, lucene::store::DataInput& in, int64_t* longs) {
  switch (bitsPerValue) {
    case 1:  decode1(in, tmp_, longs);  expand8(longs);  break;
    case 2:  decode2(in, tmp_, longs);  expand8(longs);  break;
    case 3:  decode3(in, tmp_, longs);  expand8(longs);  break;
    case 4:  decode4(in, tmp_, longs);  expand8(longs);  break;
    case 5:  decode5(in, tmp_, longs);  expand8(longs);  break;
    case 6:  decode6(in, tmp_, longs);  expand8(longs);  break;
    case 7:  decode7(in, tmp_, longs);  expand8(longs);  break;
    case 8:  decode8(in, tmp_, longs);  expand8(longs);  break;
    case 9:  decode9(in, tmp_, longs);  expand16(longs); break;
    case 10: decode10(in, tmp_, longs); expand16(longs); break;
    case 11: decode11(in, tmp_, longs); expand16(longs); break;
    case 12: decode12(in, tmp_, longs); expand16(longs); break;
    case 13: decode13(in, tmp_, longs); expand16(longs); break;
    case 14: decode14(in, tmp_, longs); expand16(longs); break;
    case 15: decode15(in, tmp_, longs); expand16(longs); break;
    case 16: decode16(in, tmp_, longs); expand16(longs); break;
    case 17: decode17(in, tmp_, longs); expand32(longs); break;
    case 18: decode18(in, tmp_, longs); expand32(longs); break;
    case 19: decode19(in, tmp_, longs); expand32(longs); break;
    case 20: decode20(in, tmp_, longs); expand32(longs); break;
    case 21: decode21(in, tmp_, longs); expand32(longs); break;
    case 22: decode22(in, tmp_, longs); expand32(longs); break;
    case 23: decode23(in, tmp_, longs); expand32(longs); break;
    case 24: decode24(in, tmp_, longs); expand32(longs); break;
    default:
      decodeSlow(bitsPerValue, in, tmp_, longs);
      expand32(longs);
      break;
  }
}

// =============================================================================
// decodeTo32 — dispatcher (leaves values packed 2-per-long)
// =============================================================================

void ForUtil::decodeTo32(int bitsPerValue, lucene::store::DataInput& in, int64_t* longs) {
  switch (bitsPerValue) {
    case 1:  decode1(in, tmp_, longs);  expand8To32(longs);  break;
    case 2:  decode2(in, tmp_, longs);  expand8To32(longs);  break;
    case 3:  decode3(in, tmp_, longs);  expand8To32(longs);  break;
    case 4:  decode4(in, tmp_, longs);  expand8To32(longs);  break;
    case 5:  decode5(in, tmp_, longs);  expand8To32(longs);  break;
    case 6:  decode6(in, tmp_, longs);  expand8To32(longs);  break;
    case 7:  decode7(in, tmp_, longs);  expand8To32(longs);  break;
    case 8:  decode8(in, tmp_, longs);  expand8To32(longs);  break;
    case 9:  decode9(in, tmp_, longs);  expand16To32(longs); break;
    case 10: decode10(in, tmp_, longs); expand16To32(longs); break;
    case 11: decode11(in, tmp_, longs); expand16To32(longs); break;
    case 12: decode12(in, tmp_, longs); expand16To32(longs); break;
    case 13: decode13(in, tmp_, longs); expand16To32(longs); break;
    case 14: decode14(in, tmp_, longs); expand16To32(longs); break;
    case 15: decode15(in, tmp_, longs); expand16To32(longs); break;
    case 16: decode16(in, tmp_, longs); expand16To32(longs); break;
    case 17: decode17(in, tmp_, longs); break;
    case 18: decode18(in, tmp_, longs); break;
    case 19: decode19(in, tmp_, longs); break;
    case 20: decode20(in, tmp_, longs); break;
    case 21: decode21(in, tmp_, longs); break;
    case 22: decode22(in, tmp_, longs); break;
    case 23: decode23(in, tmp_, longs); break;
    case 24: decode24(in, tmp_, longs); break;
    default:
      decodeSlow(bitsPerValue, in, tmp_, longs);
      break;
  }
}

// =============================================================================
// Per-bpv decode implementations — direct port of generated Java
// =============================================================================

void ForUtil::decode1(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 2);
  shiftLongs(tmp, 2, longs, 0, 7, MASK8_1);
  shiftLongs(tmp, 2, longs, 2, 6, MASK8_1);
  shiftLongs(tmp, 2, longs, 4, 5, MASK8_1);
  shiftLongs(tmp, 2, longs, 6, 4, MASK8_1);
  shiftLongs(tmp, 2, longs, 8, 3, MASK8_1);
  shiftLongs(tmp, 2, longs, 10, 2, MASK8_1);
  shiftLongs(tmp, 2, longs, 12, 1, MASK8_1);
  shiftLongs(tmp, 2, longs, 14, 0, MASK8_1);
}

void ForUtil::decode2(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 4);
  shiftLongs(tmp, 4, longs, 0, 6, MASK8_2);
  shiftLongs(tmp, 4, longs, 4, 4, MASK8_2);
  shiftLongs(tmp, 4, longs, 8, 2, MASK8_2);
  shiftLongs(tmp, 4, longs, 12, 0, MASK8_2);
}

void ForUtil::decode3(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 6);
  shiftLongs(tmp, 6, longs, 0, 5, MASK8_3);
  shiftLongs(tmp, 6, longs, 6, 2, MASK8_3);
  for (int iter = 0, tmpIdx = 0, longsIdx = 12; iter < 2; ++iter, tmpIdx += 3, longsIdx += 2) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK8_2) << 1;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 1) & MASK8_1;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK8_1) << 2;
    l1 |= (tmp[tmpIdx + 2] & MASK8_2) << 0;
    longs[longsIdx + 1] = l1;
  }
}

void ForUtil::decode4(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 8);
  shiftLongs(tmp, 8, longs, 0, 4, MASK8_4);
  shiftLongs(tmp, 8, longs, 8, 0, MASK8_4);
}

void ForUtil::decode5(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 10);
  shiftLongs(tmp, 10, longs, 0, 3, MASK8_5);
  for (int iter = 0, tmpIdx = 0, longsIdx = 10; iter < 2; ++iter, tmpIdx += 5, longsIdx += 3) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK8_3) << 2;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 1) & MASK8_2;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK8_1) << 4;
    l1 |= (tmp[tmpIdx + 2] & MASK8_3) << 1;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 2) & MASK8_1;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 3] & MASK8_2) << 3;
    l2 |= (tmp[tmpIdx + 4] & MASK8_3) << 0;
    longs[longsIdx + 2] = l2;
  }
}

void ForUtil::decode6(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 12);
  shiftLongs(tmp, 12, longs, 0, 2, MASK8_6);
  shiftLongs(tmp, 12, tmp, 0, 0, MASK8_2);
  for (int iter = 0, tmpIdx = 0, longsIdx = 12; iter < 4; ++iter, tmpIdx += 3, longsIdx += 1) {
    int64_t l0 = tmp[tmpIdx + 0] << 4;
    l0 |= tmp[tmpIdx + 1] << 2;
    l0 |= tmp[tmpIdx + 2] << 0;
    longs[longsIdx + 0] = l0;
  }
}

void ForUtil::decode7(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 14);
  shiftLongs(tmp, 14, longs, 0, 1, MASK8_7);
  shiftLongs(tmp, 14, tmp, 0, 0, MASK8_1);
  for (int iter = 0, tmpIdx = 0, longsIdx = 14; iter < 2; ++iter, tmpIdx += 7, longsIdx += 1) {
    int64_t l0 = tmp[tmpIdx + 0] << 6;
    l0 |= tmp[tmpIdx + 1] << 5;
    l0 |= tmp[tmpIdx + 2] << 4;
    l0 |= tmp[tmpIdx + 3] << 3;
    l0 |= tmp[tmpIdx + 4] << 2;
    l0 |= tmp[tmpIdx + 5] << 1;
    l0 |= tmp[tmpIdx + 6] << 0;
    longs[longsIdx + 0] = l0;
  }
}

void ForUtil::decode8(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  (void)tmp;
  in.readLongs(longs, 0, 16);
}

void ForUtil::decode9(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 18);
  shiftLongs(tmp, 18, longs, 0, 7, MASK16_9);
  for (int iter = 0, tmpIdx = 0, longsIdx = 18; iter < 2; ++iter, tmpIdx += 9, longsIdx += 7) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK16_7) << 2;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 5) & MASK16_2;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK16_5) << 4;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 3) & MASK16_4;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 2] & MASK16_3) << 6;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 1) & MASK16_6;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 3] & MASK16_1) << 8;
    l3 |= (tmp[tmpIdx + 4] & MASK16_7) << 1;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 5]) >> 6) & MASK16_1;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 5] & MASK16_6) << 3;
    l4 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 6]) >> 4) & MASK16_3;
    longs[longsIdx + 4] = l4;
    int64_t l5 = (tmp[tmpIdx + 6] & MASK16_4) << 5;
    l5 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 7]) >> 2) & MASK16_5;
    longs[longsIdx + 5] = l5;
    int64_t l6 = (tmp[tmpIdx + 7] & MASK16_2) << 7;
    l6 |= (tmp[tmpIdx + 8] & MASK16_7) << 0;
    longs[longsIdx + 6] = l6;
  }
}

void ForUtil::decode10(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 20);
  shiftLongs(tmp, 20, longs, 0, 6, MASK16_10);
  for (int iter = 0, tmpIdx = 0, longsIdx = 20; iter < 4; ++iter, tmpIdx += 5, longsIdx += 3) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK16_6) << 4;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 2) & MASK16_4;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK16_2) << 8;
    l1 |= (tmp[tmpIdx + 2] & MASK16_6) << 2;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 4) & MASK16_2;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 3] & MASK16_4) << 6;
    l2 |= (tmp[tmpIdx + 4] & MASK16_6) << 0;
    longs[longsIdx + 2] = l2;
  }
}

void ForUtil::decode11(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 22);
  shiftLongs(tmp, 22, longs, 0, 5, MASK16_11);
  for (int iter = 0, tmpIdx = 0, longsIdx = 22; iter < 2; ++iter, tmpIdx += 11, longsIdx += 5) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK16_5) << 6;
    l0 |= (tmp[tmpIdx + 1] & MASK16_5) << 1;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 4) & MASK16_1;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 2] & MASK16_4) << 7;
    l1 |= (tmp[tmpIdx + 3] & MASK16_5) << 2;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 4]) >> 3) & MASK16_2;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 4] & MASK16_3) << 8;
    l2 |= (tmp[tmpIdx + 5] & MASK16_5) << 3;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 6]) >> 2) & MASK16_3;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 6] & MASK16_2) << 9;
    l3 |= (tmp[tmpIdx + 7] & MASK16_5) << 4;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 8]) >> 1) & MASK16_4;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 8] & MASK16_1) << 10;
    l4 |= (tmp[tmpIdx + 9] & MASK16_5) << 5;
    l4 |= (tmp[tmpIdx + 10] & MASK16_5) << 0;
    longs[longsIdx + 4] = l4;
  }
}

void ForUtil::decode12(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 24);
  shiftLongs(tmp, 24, longs, 0, 4, MASK16_12);
  shiftLongs(tmp, 24, tmp, 0, 0, MASK16_4);
  for (int iter = 0, tmpIdx = 0, longsIdx = 24; iter < 8; ++iter, tmpIdx += 3, longsIdx += 1) {
    int64_t l0 = tmp[tmpIdx + 0] << 8;
    l0 |= tmp[tmpIdx + 1] << 4;
    l0 |= tmp[tmpIdx + 2] << 0;
    longs[longsIdx + 0] = l0;
  }
}

void ForUtil::decode13(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 26);
  shiftLongs(tmp, 26, longs, 0, 3, MASK16_13);
  for (int iter = 0, tmpIdx = 0, longsIdx = 26; iter < 2; ++iter, tmpIdx += 13, longsIdx += 3) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK16_3) << 10;
    l0 |= (tmp[tmpIdx + 1] & MASK16_3) << 7;
    l0 |= (tmp[tmpIdx + 2] & MASK16_3) << 4;
    l0 |= (tmp[tmpIdx + 3] & MASK16_3) << 1;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 4]) >> 2) & MASK16_1;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 4] & MASK16_2) << 11;
    l1 |= (tmp[tmpIdx + 5] & MASK16_3) << 8;
    l1 |= (tmp[tmpIdx + 6] & MASK16_3) << 5;
    l1 |= (tmp[tmpIdx + 7] & MASK16_3) << 2;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 8]) >> 1) & MASK16_2;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 8] & MASK16_1) << 12;
    l2 |= (tmp[tmpIdx + 9] & MASK16_3) << 9;
    l2 |= (tmp[tmpIdx + 10] & MASK16_3) << 6;
    l2 |= (tmp[tmpIdx + 11] & MASK16_3) << 3;
    l2 |= (tmp[tmpIdx + 12] & MASK16_3) << 0;
    longs[longsIdx + 2] = l2;
  }
}

void ForUtil::decode14(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 28);
  shiftLongs(tmp, 28, longs, 0, 2, MASK16_14);
  shiftLongs(tmp, 28, tmp, 0, 0, MASK16_2);
  for (int iter = 0, tmpIdx = 0, longsIdx = 28; iter < 4; ++iter, tmpIdx += 7, longsIdx += 1) {
    int64_t l0 = tmp[tmpIdx + 0] << 12;
    l0 |= tmp[tmpIdx + 1] << 10;
    l0 |= tmp[tmpIdx + 2] << 8;
    l0 |= tmp[tmpIdx + 3] << 6;
    l0 |= tmp[tmpIdx + 4] << 4;
    l0 |= tmp[tmpIdx + 5] << 2;
    l0 |= tmp[tmpIdx + 6] << 0;
    longs[longsIdx + 0] = l0;
  }
}

void ForUtil::decode15(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 30);
  shiftLongs(tmp, 30, longs, 0, 1, MASK16_15);
  shiftLongs(tmp, 30, tmp, 0, 0, MASK16_1);
  for (int iter = 0, tmpIdx = 0, longsIdx = 30; iter < 2; ++iter, tmpIdx += 15, longsIdx += 1) {
    int64_t l0 = tmp[tmpIdx + 0] << 14;
    l0 |= tmp[tmpIdx + 1] << 13;
    l0 |= tmp[tmpIdx + 2] << 12;
    l0 |= tmp[tmpIdx + 3] << 11;
    l0 |= tmp[tmpIdx + 4] << 10;
    l0 |= tmp[tmpIdx + 5] << 9;
    l0 |= tmp[tmpIdx + 6] << 8;
    l0 |= tmp[tmpIdx + 7] << 7;
    l0 |= tmp[tmpIdx + 8] << 6;
    l0 |= tmp[tmpIdx + 9] << 5;
    l0 |= tmp[tmpIdx + 10] << 4;
    l0 |= tmp[tmpIdx + 11] << 3;
    l0 |= tmp[tmpIdx + 12] << 2;
    l0 |= tmp[tmpIdx + 13] << 1;
    l0 |= tmp[tmpIdx + 14] << 0;
    longs[longsIdx + 0] = l0;
  }
}

void ForUtil::decode16(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  (void)tmp;
  in.readLongs(longs, 0, 32);
}

void ForUtil::decode17(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 34);
  shiftLongs(tmp, 34, longs, 0, 15, MASK32_17);
  for (int iter = 0, tmpIdx = 0, longsIdx = 34; iter < 2; ++iter, tmpIdx += 17, longsIdx += 15) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_15) << 2;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 13) & MASK32_2;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK32_13) << 4;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 11) & MASK32_4;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 2] & MASK32_11) << 6;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 9) & MASK32_6;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 3] & MASK32_9) << 8;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 4]) >> 7) & MASK32_8;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 4] & MASK32_7) << 10;
    l4 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 5]) >> 5) & MASK32_10;
    longs[longsIdx + 4] = l4;
    int64_t l5 = (tmp[tmpIdx + 5] & MASK32_5) << 12;
    l5 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 6]) >> 3) & MASK32_12;
    longs[longsIdx + 5] = l5;
    int64_t l6 = (tmp[tmpIdx + 6] & MASK32_3) << 14;
    l6 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 7]) >> 1) & MASK32_14;
    longs[longsIdx + 6] = l6;
    int64_t l7 = (tmp[tmpIdx + 7] & MASK32_1) << 16;
    l7 |= (tmp[tmpIdx + 8] & MASK32_15) << 1;
    l7 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 9]) >> 14) & MASK32_1;
    longs[longsIdx + 7] = l7;
    int64_t l8 = (tmp[tmpIdx + 9] & MASK32_14) << 3;
    l8 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 10]) >> 12) & MASK32_3;
    longs[longsIdx + 8] = l8;
    int64_t l9 = (tmp[tmpIdx + 10] & MASK32_12) << 5;
    l9 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 11]) >> 10) & MASK32_5;
    longs[longsIdx + 9] = l9;
    int64_t l10 = (tmp[tmpIdx + 11] & MASK32_10) << 7;
    l10 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 12]) >> 8) & MASK32_7;
    longs[longsIdx + 10] = l10;
    int64_t l11 = (tmp[tmpIdx + 12] & MASK32_8) << 9;
    l11 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 13]) >> 6) & MASK32_9;
    longs[longsIdx + 11] = l11;
    int64_t l12 = (tmp[tmpIdx + 13] & MASK32_6) << 11;
    l12 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 14]) >> 4) & MASK32_11;
    longs[longsIdx + 12] = l12;
    int64_t l13 = (tmp[tmpIdx + 14] & MASK32_4) << 13;
    l13 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 15]) >> 2) & MASK32_13;
    longs[longsIdx + 13] = l13;
    int64_t l14 = (tmp[tmpIdx + 15] & MASK32_2) << 15;
    l14 |= (tmp[tmpIdx + 16] & MASK32_15) << 0;
    longs[longsIdx + 14] = l14;
  }
}

void ForUtil::decode18(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 36);
  shiftLongs(tmp, 36, longs, 0, 14, MASK32_18);
  for (int iter = 0, tmpIdx = 0, longsIdx = 36; iter < 4; ++iter, tmpIdx += 9, longsIdx += 7) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_14) << 4;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 10) & MASK32_4;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK32_10) << 8;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 6) & MASK32_8;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 2] & MASK32_6) << 12;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 2) & MASK32_12;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 3] & MASK32_2) << 16;
    l3 |= (tmp[tmpIdx + 4] & MASK32_14) << 2;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 5]) >> 12) & MASK32_2;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 5] & MASK32_12) << 6;
    l4 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 6]) >> 8) & MASK32_6;
    longs[longsIdx + 4] = l4;
    int64_t l5 = (tmp[tmpIdx + 6] & MASK32_8) << 10;
    l5 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 7]) >> 4) & MASK32_10;
    longs[longsIdx + 5] = l5;
    int64_t l6 = (tmp[tmpIdx + 7] & MASK32_4) << 14;
    l6 |= (tmp[tmpIdx + 8] & MASK32_14) << 0;
    longs[longsIdx + 6] = l6;
  }
}

void ForUtil::decode19(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 38);
  shiftLongs(tmp, 38, longs, 0, 13, MASK32_19);
  for (int iter = 0, tmpIdx = 0, longsIdx = 38; iter < 2; ++iter, tmpIdx += 19, longsIdx += 13) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_13) << 6;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 7) & MASK32_6;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK32_7) << 12;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 1) & MASK32_12;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 2] & MASK32_1) << 18;
    l2 |= (tmp[tmpIdx + 3] & MASK32_13) << 5;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 4]) >> 8) & MASK32_5;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 4] & MASK32_8) << 11;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 5]) >> 2) & MASK32_11;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 5] & MASK32_2) << 17;
    l4 |= (tmp[tmpIdx + 6] & MASK32_13) << 4;
    l4 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 7]) >> 9) & MASK32_4;
    longs[longsIdx + 4] = l4;
    int64_t l5 = (tmp[tmpIdx + 7] & MASK32_9) << 10;
    l5 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 8]) >> 3) & MASK32_10;
    longs[longsIdx + 5] = l5;
    int64_t l6 = (tmp[tmpIdx + 8] & MASK32_3) << 16;
    l6 |= (tmp[tmpIdx + 9] & MASK32_13) << 3;
    l6 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 10]) >> 10) & MASK32_3;
    longs[longsIdx + 6] = l6;
    int64_t l7 = (tmp[tmpIdx + 10] & MASK32_10) << 9;
    l7 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 11]) >> 4) & MASK32_9;
    longs[longsIdx + 7] = l7;
    int64_t l8 = (tmp[tmpIdx + 11] & MASK32_4) << 15;
    l8 |= (tmp[tmpIdx + 12] & MASK32_13) << 2;
    l8 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 13]) >> 11) & MASK32_2;
    longs[longsIdx + 8] = l8;
    int64_t l9 = (tmp[tmpIdx + 13] & MASK32_11) << 8;
    l9 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 14]) >> 5) & MASK32_8;
    longs[longsIdx + 9] = l9;
    int64_t l10 = (tmp[tmpIdx + 14] & MASK32_5) << 14;
    l10 |= (tmp[tmpIdx + 15] & MASK32_13) << 1;
    l10 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 16]) >> 12) & MASK32_1;
    longs[longsIdx + 10] = l10;
    int64_t l11 = (tmp[tmpIdx + 16] & MASK32_12) << 7;
    l11 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 17]) >> 6) & MASK32_7;
    longs[longsIdx + 11] = l11;
    int64_t l12 = (tmp[tmpIdx + 17] & MASK32_6) << 13;
    l12 |= (tmp[tmpIdx + 18] & MASK32_13) << 0;
    longs[longsIdx + 12] = l12;
  }
}

void ForUtil::decode20(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 40);
  shiftLongs(tmp, 40, longs, 0, 12, MASK32_20);
  for (int iter = 0, tmpIdx = 0, longsIdx = 40; iter < 8; ++iter, tmpIdx += 5, longsIdx += 3) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_12) << 8;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 4) & MASK32_8;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK32_4) << 16;
    l1 |= (tmp[tmpIdx + 2] & MASK32_12) << 4;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 8) & MASK32_4;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 3] & MASK32_8) << 12;
    l2 |= (tmp[tmpIdx + 4] & MASK32_12) << 0;
    longs[longsIdx + 2] = l2;
  }
}

void ForUtil::decode21(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 42);
  shiftLongs(tmp, 42, longs, 0, 11, MASK32_21);
  for (int iter = 0, tmpIdx = 0, longsIdx = 42; iter < 2; ++iter, tmpIdx += 21, longsIdx += 11) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_11) << 10;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 1]) >> 1) & MASK32_10;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 1] & MASK32_1) << 20;
    l1 |= (tmp[tmpIdx + 2] & MASK32_11) << 9;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 3]) >> 2) & MASK32_9;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 3] & MASK32_2) << 19;
    l2 |= (tmp[tmpIdx + 4] & MASK32_11) << 8;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 5]) >> 3) & MASK32_8;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 5] & MASK32_3) << 18;
    l3 |= (tmp[tmpIdx + 6] & MASK32_11) << 7;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 7]) >> 4) & MASK32_7;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 7] & MASK32_4) << 17;
    l4 |= (tmp[tmpIdx + 8] & MASK32_11) << 6;
    l4 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 9]) >> 5) & MASK32_6;
    longs[longsIdx + 4] = l4;
    int64_t l5 = (tmp[tmpIdx + 9] & MASK32_5) << 16;
    l5 |= (tmp[tmpIdx + 10] & MASK32_11) << 5;
    l5 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 11]) >> 6) & MASK32_5;
    longs[longsIdx + 5] = l5;
    int64_t l6 = (tmp[tmpIdx + 11] & MASK32_6) << 15;
    l6 |= (tmp[tmpIdx + 12] & MASK32_11) << 4;
    l6 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 13]) >> 7) & MASK32_4;
    longs[longsIdx + 6] = l6;
    int64_t l7 = (tmp[tmpIdx + 13] & MASK32_7) << 14;
    l7 |= (tmp[tmpIdx + 14] & MASK32_11) << 3;
    l7 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 15]) >> 8) & MASK32_3;
    longs[longsIdx + 7] = l7;
    int64_t l8 = (tmp[tmpIdx + 15] & MASK32_8) << 13;
    l8 |= (tmp[tmpIdx + 16] & MASK32_11) << 2;
    l8 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 17]) >> 9) & MASK32_2;
    longs[longsIdx + 8] = l8;
    int64_t l9 = (tmp[tmpIdx + 17] & MASK32_9) << 12;
    l9 |= (tmp[tmpIdx + 18] & MASK32_11) << 1;
    l9 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 19]) >> 10) & MASK32_1;
    longs[longsIdx + 9] = l9;
    int64_t l10 = (tmp[tmpIdx + 19] & MASK32_10) << 11;
    l10 |= (tmp[tmpIdx + 20] & MASK32_11) << 0;
    longs[longsIdx + 10] = l10;
  }
}

void ForUtil::decode22(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 44);
  shiftLongs(tmp, 44, longs, 0, 10, MASK32_22);
  for (int iter = 0, tmpIdx = 0, longsIdx = 44; iter < 4; ++iter, tmpIdx += 11, longsIdx += 5) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_10) << 12;
    l0 |= (tmp[tmpIdx + 1] & MASK32_10) << 2;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 8) & MASK32_2;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 2] & MASK32_8) << 14;
    l1 |= (tmp[tmpIdx + 3] & MASK32_10) << 4;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 4]) >> 6) & MASK32_4;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 4] & MASK32_6) << 16;
    l2 |= (tmp[tmpIdx + 5] & MASK32_10) << 6;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 6]) >> 4) & MASK32_6;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 6] & MASK32_4) << 18;
    l3 |= (tmp[tmpIdx + 7] & MASK32_10) << 8;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 8]) >> 2) & MASK32_8;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 8] & MASK32_2) << 20;
    l4 |= (tmp[tmpIdx + 9] & MASK32_10) << 10;
    l4 |= (tmp[tmpIdx + 10] & MASK32_10) << 0;
    longs[longsIdx + 4] = l4;
  }
}

void ForUtil::decode23(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 46);
  shiftLongs(tmp, 46, longs, 0, 9, MASK32_23);
  for (int iter = 0, tmpIdx = 0, longsIdx = 46; iter < 2; ++iter, tmpIdx += 23, longsIdx += 9) {
    int64_t l0 = (tmp[tmpIdx + 0] & MASK32_9) << 14;
    l0 |= (tmp[tmpIdx + 1] & MASK32_9) << 5;
    l0 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 2]) >> 4) & MASK32_5;
    longs[longsIdx + 0] = l0;
    int64_t l1 = (tmp[tmpIdx + 2] & MASK32_4) << 19;
    l1 |= (tmp[tmpIdx + 3] & MASK32_9) << 10;
    l1 |= (tmp[tmpIdx + 4] & MASK32_9) << 1;
    l1 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 5]) >> 8) & MASK32_1;
    longs[longsIdx + 1] = l1;
    int64_t l2 = (tmp[tmpIdx + 5] & MASK32_8) << 15;
    l2 |= (tmp[tmpIdx + 6] & MASK32_9) << 6;
    l2 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 7]) >> 3) & MASK32_6;
    longs[longsIdx + 2] = l2;
    int64_t l3 = (tmp[tmpIdx + 7] & MASK32_3) << 20;
    l3 |= (tmp[tmpIdx + 8] & MASK32_9) << 11;
    l3 |= (tmp[tmpIdx + 9] & MASK32_9) << 2;
    l3 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 10]) >> 7) & MASK32_2;
    longs[longsIdx + 3] = l3;
    int64_t l4 = (tmp[tmpIdx + 10] & MASK32_7) << 16;
    l4 |= (tmp[tmpIdx + 11] & MASK32_9) << 7;
    l4 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 12]) >> 2) & MASK32_7;
    longs[longsIdx + 4] = l4;
    int64_t l5 = (tmp[tmpIdx + 12] & MASK32_2) << 21;
    l5 |= (tmp[tmpIdx + 13] & MASK32_9) << 12;
    l5 |= (tmp[tmpIdx + 14] & MASK32_9) << 3;
    l5 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 15]) >> 6) & MASK32_3;
    longs[longsIdx + 5] = l5;
    int64_t l6 = (tmp[tmpIdx + 15] & MASK32_6) << 17;
    l6 |= (tmp[tmpIdx + 16] & MASK32_9) << 8;
    l6 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 17]) >> 1) & MASK32_8;
    longs[longsIdx + 6] = l6;
    int64_t l7 = (tmp[tmpIdx + 17] & MASK32_1) << 22;
    l7 |= (tmp[tmpIdx + 18] & MASK32_9) << 13;
    l7 |= (tmp[tmpIdx + 19] & MASK32_9) << 4;
    l7 |= static_cast<int64_t>(static_cast<uint64_t>(tmp[tmpIdx + 20]) >> 5) & MASK32_4;
    longs[longsIdx + 7] = l7;
    int64_t l8 = (tmp[tmpIdx + 20] & MASK32_5) << 18;
    l8 |= (tmp[tmpIdx + 21] & MASK32_9) << 9;
    l8 |= (tmp[tmpIdx + 22] & MASK32_9) << 0;
    longs[longsIdx + 8] = l8;
  }
}

void ForUtil::decode24(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs) {
  in.readLongs(tmp, 0, 48);
  shiftLongs(tmp, 48, longs, 0, 8, MASK32_24);
  shiftLongs(tmp, 48, tmp, 0, 0, MASK32_8);
  for (int iter = 0, tmpIdx = 0, longsIdx = 48; iter < 16; ++iter, tmpIdx += 3, longsIdx += 1) {
    int64_t l0 = tmp[tmpIdx + 0] << 16;
    l0 |= tmp[tmpIdx + 1] << 8;
    l0 |= tmp[tmpIdx + 2] << 0;
    longs[longsIdx + 0] = l0;
  }
}

}  // namespace lucene::codecs::lucene90
