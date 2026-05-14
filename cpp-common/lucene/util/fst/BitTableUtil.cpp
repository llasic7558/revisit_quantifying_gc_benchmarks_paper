// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/BitTableUtil.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "BitTableUtil.hpp"

#include <cassert>
#include <cstdint>

namespace lucene::util::fst {

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

int64_t BitTableUtil::readByte(BytesReader& reader) {
  return static_cast<int64_t>(reader.readByte() & 0xFF);
}

int64_t BitTableUtil::readUpTo8Bytes(int numBytes, BytesReader& reader) {
  assert(numBytes > 0 && numBytes <= 8);
  int64_t l = readByte(reader);
  int shift = 0;
  while (--numBytes != 0) {
    l |= readByte(reader) << (shift += 8);
  }
  return l;
}

int BitTableUtil::bitCount8Bytes(BytesReader& reader) {
  // Java: Long.bitCount(reader.readLong())
  // readLong() reads 8 bytes big-endian.  For bit counting the byte order does
  // not matter.
  int64_t v = reader.readLong();
  return static_cast<int>(__builtin_popcountll(static_cast<uint64_t>(v)));
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

bool BitTableUtil::isBitSet(int bitIndex, BytesReader& reader) {
  assert(bitIndex >= 0);
  reader.skipBytes(static_cast<size_t>(bitIndex >> 3));
  return (readByte(reader) & (1LL << (bitIndex & 7))) != 0;
}

int BitTableUtil::countBits(int bitTableBytes, BytesReader& reader) {
  assert(bitTableBytes >= 0);
  int bitCount = 0;
  // Process 8 bytes at a time.
  for (int i = bitTableBytes >> 3; i > 0; --i) {
    bitCount += bitCount8Bytes(reader);
  }
  int numRemainingBytes = bitTableBytes & 7;  // bitTableBytes & (Long.BYTES - 1)
  if (numRemainingBytes != 0) {
    int64_t v = readUpTo8Bytes(numRemainingBytes, reader);
    bitCount += static_cast<int>(__builtin_popcountll(static_cast<uint64_t>(v)));
  }
  return bitCount;
}

int BitTableUtil::countBitsUpTo(int bitIndex, BytesReader& reader) {
  assert(bitIndex >= 0);
  int bitCount = 0;
  // Process whole 64-bit words (each covering 64 bits = 8 bytes).
  for (int i = bitIndex >> 6; i > 0; --i) {
    bitCount += bitCount8Bytes(reader);
  }
  int remainingBits = bitIndex & 63;  // bitIndex & (Long.SIZE - 1)
  if (remainingBits != 0) {
    int numRemainingBytes = (remainingBits + 7) >> 3;
    // Mask: 1s on the right up to bitIndex exclusive.
    int64_t mask = (1LL << bitIndex) - 1LL;  // shifts are mod 64 in Java
    int64_t v = readUpTo8Bytes(numRemainingBytes, reader) & mask;
    bitCount += static_cast<int>(__builtin_popcountll(static_cast<uint64_t>(v)));
  }
  return bitCount;
}

int BitTableUtil::nextBitSet(int bitIndex, int bitTableBytes, BytesReader& reader) {
  assert(bitIndex >= -1 && bitIndex < bitTableBytes * 8);
  int byteIndex = bitIndex / 8;
  int mask = -1 << ((bitIndex + 1) & 7);
  int i;
  if (mask == -1 && bitIndex != -1) {
    reader.skipBytes(static_cast<size_t>(byteIndex + 1));
    i = 0;
  } else {
    reader.skipBytes(static_cast<size_t>(byteIndex));
    i = (reader.readByte() & 0xFF) & mask;
  }
  while (i == 0) {
    if (++byteIndex == bitTableBytes) {
      return -1;
    }
    i = reader.readByte() & 0xFF;
  }
  return __builtin_ctz(static_cast<unsigned>(i)) + (byteIndex << 3);
}

int BitTableUtil::previousBitSet(int bitIndex, BytesReader& reader) {
  assert(bitIndex >= 0);
  int byteIndex = bitIndex >> 3;
  // Remember base position so we can seek backwards using setPosition().
  int64_t basePos = reader.getPosition();
  reader.skipBytes(static_cast<size_t>(byteIndex));
  int mask = (1 << (bitIndex & 7)) - 1;
  int i = (reader.readByte() & 0xFF) & mask;
  while (i == 0) {
    if (byteIndex-- == 0) {
      return -1;
    }
    // Java: reader.skipBytes(-2) — go back to the previous byte.
    // We use setPosition() to avoid unsigned-wrap issues with size_t.
    reader.setPosition(basePos + byteIndex);
    i = reader.readByte() & 0xFF;
  }
  // Java: (Integer.SIZE - 1) - Integer.numberOfLeadingZeros(i) + (byteIndex << 3)
  int highBit = 31 - __builtin_clz(static_cast<unsigned>(i));
  return highBit + (byteIndex << 3);
}

}  // namespace lucene::util::fst
