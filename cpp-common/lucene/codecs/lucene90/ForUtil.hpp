// This file has been automatically generated and ported to C++, DO NOT EDIT
// Ported from Lucene 9.7.0 ForUtil.java (Phase 2 Task 11)

#pragma once

#include <cstdint>

#include "../../store/DataInput.hpp"
#include "../../store/DataOutput.hpp"

namespace lucene::codecs::lucene90 {

/**
 * Decodes (and encodes) 128-integer blocks packed at a fixed bits-per-value.
 *
 * Inspired from https://fulmicoton.com/posts/bitpacking/
 * Encodes multiple integers in a long to get SIMD-like speedups.
 * If bitsPerValue <= 8 then we pack 8 ints per long
 * else if bitsPerValue <= 16 we pack 4 ints per long
 * else we pack 2 ints per long
 */
class ForUtil {
 public:
  static constexpr int BLOCK_SIZE = 128;

  ForUtil();

  /**
   * Encode 128 integers from {@code longs} into {@code out}.
   * NOTE: Phase 2 read-side only — encoder is a stub.
   * TODO(Phase 4): port full encoder if needed.
   */
  void encode(const int64_t* longs, int bitsPerValue, lucene::store::DataOutput& out);

  /** Number of bytes required to encode 128 integers of {@code bitsPerValue} bits per value. */
  int numBytes(int bitsPerValue) const;

  /** Decode 128 integers into {@code longs}. */
  void decode(int bitsPerValue, lucene::store::DataInput& in, int64_t* longs);

  /**
   * Decodes 128 integers into 64 longs such that each long contains two values,
   * each represented with 32 bits.  Values [0..63] are encoded in the high-order
   * bits of longs[0..63], and values [64..127] in the low-order bits.
   */
  void decodeTo32(int bitsPerValue, lucene::store::DataInput& in, int64_t* longs);

 private:
  static constexpr int BLOCK_SIZE_LOG2 = 7;

  int64_t tmp_[BLOCK_SIZE / 2];

  // --- mask helpers ---
  static int64_t expandMask32(int64_t mask32);
  static int64_t expandMask16(int64_t mask16);
  static int64_t expandMask8(int64_t mask8);
  static int64_t mask32(int bpv);
  static int64_t mask16(int bpv);
  static int64_t mask8(int bpv);

  // --- expand/collapse helpers ---
  static void expand8(int64_t* arr);
  static void expand8To32(int64_t* arr);
  static void collapse8(int64_t* arr);
  static void expand16(int64_t* arr);
  static void expand16To32(int64_t* arr);
  static void collapse16(int64_t* arr);
  static void expand32(int64_t* arr);
  static void collapse32(int64_t* arr);

  // --- generic decode helpers ---
  static void shiftLongs(const int64_t* a, int count, int64_t* b, int bi, int shift, int64_t mask);
  static void decodeSlow(int bitsPerValue, lucene::store::DataInput& in, int64_t* tmp,
                         int64_t* longs);

  // --- per-bpv decode specializations (bpv 1..24) ---
  static void decode1(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode2(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode3(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode4(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode5(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode6(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode7(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode8(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode9(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode10(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode11(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode12(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode13(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode14(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode15(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode16(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode17(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode18(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode19(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode20(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode21(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode22(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode23(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
  static void decode24(lucene::store::DataInput& in, int64_t* tmp, int64_t* longs);
};

}  // namespace lucene::codecs::lucene90
