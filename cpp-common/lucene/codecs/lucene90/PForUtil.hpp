// Ported from Lucene 9.7.0 PForUtil.java (Phase 2 Task 12)
// Patched Frame Of Reference: wraps ForUtil with exception handling for
// outlier large values.

#pragma once

#include <cstdint>

#include "../../store/DataInput.hpp"
#include "../../store/DataOutput.hpp"
#include "ForUtil.hpp"

namespace lucene::codecs::lucene90 {

/**
 * Utility class to encode/decode sequences of 128 small positive integers
 * using Patched Frame Of Reference (PFOR) coding.
 *
 * Most values are encoded with a base bits-per-value; up to MAX_EXCEPTIONS=7
 * outlier values are stored as "exceptions" appended after the main payload.
 */
class PForUtil {
 public:
  static constexpr int MAX_EXCEPTIONS = 7;

  explicit PForUtil(ForUtil& forUtil);

  /** Encode 128 integers from {@code longs} into {@code out}. */
  void encode(int64_t* longs, lucene::store::DataOutput& out);

  /** Decode 128 integers into {@code longs}. */
  void decode(lucene::store::DataInput& in, int64_t* longs);

  /**
   * Decode deltas, compute the prefix sum and add {@code base} to all decoded
   * longs. Values are packed two-per-long (32-bit lanes) on entry via decodeTo32.
   */
  void decodeAndPrefixSum(lucene::store::DataInput& in, int64_t base, int64_t* longs);

  /** Skip 128 integers without decoding them. */
  void skip(lucene::store::DataInput& in);

  /** Check whether all 128 values in {@code longs} are equal. */
  static bool allEqual(const int64_t* longs);

 private:
  ForUtil& forUtil_;
  // buffer for reading exception data; each exception uses two bytes
  uint8_t exceptionBuff_[MAX_EXCEPTIONS * 2];

  // --- prefix sum helpers ---
  static void prefixSumOfOnes(int64_t* longs, int64_t base);
  static void prefixSumOf(int64_t* longs, int64_t base, int64_t val);
  static void fillSameValue32(int64_t* longs, int64_t val);
  void applyExceptions32(int bitsPerValue, int numExceptions,
                         lucene::store::DataInput& in, int64_t* longs);

 public:
  // Public so that EverythingEnum / BlockDocsEnum (Task 15) can call directly.
  static void prefixSum32(int64_t* longs, int64_t base);

 private:
  static void expand32(int64_t* longs);
  static void innerPrefixSum32(int64_t* longs);
};

}  // namespace lucene::codecs::lucene90
