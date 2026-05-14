#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/BitTableUtil.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "BytesReader.hpp"

#include <cstdint>

namespace lucene::util::fst {

/**
 * Static helpers for FST Arc bit-tables (ARCS_FOR_DIRECT_ADDRESSING nodes).
 *
 * Java: BitTableUtil (package-private class).
 */
class BitTableUtil {
 public:
  /**
   * Returns whether the bit at bitIndex (zero-based) is set.
   * Reader must be positioned at the start of the bit-table.
   */
  static bool isBitSet(int bitIndex, BytesReader& reader);

  /**
   * Count all bits set in bitTableBytes bytes.
   * Reader must be positioned at the start of the bit-table.
   */
  static int countBits(int bitTableBytes, BytesReader& reader);

  /**
   * Count bits set up to bitIndex (exclusive).
   * Reader must be positioned at the start of the bit-table.
   */
  static int countBitsUpTo(int bitIndex, BytesReader& reader);

  /**
   * Return the index of the next bit set after bitIndex (-1 if none).
   * Reader must be positioned at the start of the bit-table.
   */
  static int nextBitSet(int bitIndex, int bitTableBytes, BytesReader& reader);

  /**
   * Return the index of the previous bit set before bitIndex (-1 if none).
   * Reader must be positioned at the start of the bit-table.
   * Supports negative skip (reverse BytesReader).
   */
  static int previousBitSet(int bitIndex, BytesReader& reader);

 private:
  static int64_t readByte(BytesReader& reader);
  static int64_t readUpTo8Bytes(int numBytes, BytesReader& reader);
  static int bitCount8Bytes(BytesReader& reader);
};

}  // namespace lucene::util::fst
