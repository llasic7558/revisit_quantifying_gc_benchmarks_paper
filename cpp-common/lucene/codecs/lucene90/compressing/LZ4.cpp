// C++ port of org.apache.lucene.util.compress.LZ4 (Lucene 9.7.0).
//
// Phase 2 Task 21 (decompressor).
// Phase 4 Task 9 (FastCompressionHashTable + compressor).
//
// Key correctness notes:
//   - All byte values are treated as unsigned (& 0xFF).
//   - matchDec is the back-reference distance written by Lucene's
//     DataOutput.writeShort (little-endian, Lucene 9.x), so readShort() & 0xFFFF is correct.
//   - Overlapping matches (matchDec < matchLen) must use a byte-by-byte loop.
//   - fastLen rounds matchLen up to the next multiple of 8 for the non-overlap
//     branch; dOff advances by the actual matchLen, not fastLen.

#include "LZ4.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <memory>
#include <numeric>
#include <vector>

namespace lucene::codecs::lucene90::compressing {

// ---------------------------------------------------------------------------
// Helper functions for compression
// ---------------------------------------------------------------------------

namespace {

// Hash function for 4 bytes of input.
// Uses unsigned arithmetic so the right shift is logical (zero-fill),
// matching Java's `>>>` operator. With signed int32_t the sign bit would
// propagate and produce negative indices → out-of-bounds in the hash table.
inline int32_t hash(int32_t i, int32_t hashBits) {
  const uint32_t mixed = static_cast<uint32_t>(i) * 0x9E3779B1u;
  return static_cast<int32_t>(mixed >> (32 - hashBits));
}

// Read a 4-byte little-endian integer from bytes at offset i
// Caller must ensure i+3 is within bounds
inline int32_t readInt(const uint8_t* buf, int32_t i) {
  return static_cast<int32_t>(buf[i]) |
         (static_cast<int32_t>(buf[i + 1]) << 8) |
         (static_cast<int32_t>(buf[i + 2]) << 16) |
         (static_cast<int32_t>(buf[i + 3]) << 24);
}

// Count common bytes between two positions in the same buffer up to limit.
// Arrays.mismatch returns the index of the first mismatch, or -1 if all match up to limit.
inline int32_t commonBytes(const uint8_t* b, int32_t o1, int32_t o2, int32_t limit) {
  assert(o1 < o2);
  // Find first byte position where bytes differ, searching from o1 and o2 up to limit.
  int32_t count = 0;
  while (o1 + count < limit && o2 + count < limit && b[o1 + count] == b[o2 + count]) {
    ++count;
  }
  return count;
}

// Encode a variable-length integer
void encodeLen(int32_t len, lucene::store::DataOutput& out) {
  while (len >= 0xFF) {
    out.writeByte(static_cast<uint8_t>(0xFF));
    len -= 0xFF;
  }
  out.writeByte(static_cast<uint8_t>(len));
}

// Encode literal bytes
void encodeLiterals(const uint8_t* bytes, int32_t token, int32_t anchor,
                    int32_t literalLen, lucene::store::DataOutput& out) {
  out.writeByte(static_cast<uint8_t>(token));

  // Encode literal length
  if (literalLen >= 0x0F) {
    encodeLen(literalLen - 0x0F, out);
  }

  // Encode literals
  out.writeBytes(bytes + anchor, static_cast<size_t>(literalLen));
}

// Encode the last literals
void encodeLastLiterals(const uint8_t* bytes, int32_t anchor, int32_t literalLen,
                        lucene::store::DataOutput& out) {
  const int32_t token = (std::min(literalLen, 0x0F) << 4);
  encodeLiterals(bytes, token, anchor, literalLen, out);
}

// Encode a sequence (literals + match)
void encodeSequence(const uint8_t* bytes, int32_t anchor, int32_t matchRef,
                    int32_t matchOff, int32_t matchLen,
                    lucene::store::DataOutput& out) {
  const int32_t literalLen = matchOff - anchor;
  assert(matchLen >= 4);

  // Encode token
  const int32_t token = (std::min(literalLen, 0x0F) << 4) |
                        std::min(matchLen - 4, 0x0F);
  encodeLiterals(bytes, token, anchor, literalLen, out);

  // Encode match distance
  const int32_t matchDec = matchOff - matchRef;
  assert(matchDec > 0 && matchDec < (1 << 16));
  out.writeShort(static_cast<int16_t>(matchDec));

  // Encode match length
  if (matchLen >= static_cast<int32_t>(LZ4::MIN_MATCH) + 0x0F) {
    encodeLen(matchLen - 0x0F - static_cast<int32_t>(LZ4::MIN_MATCH), out);
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// FastCompressionHashTable implementation
// ---------------------------------------------------------------------------

LZ4::FastCompressionHashTable::FastCompressionHashTable() = default;

void LZ4::FastCompressionHashTable::reset(const uint8_t* bytes, int32_t off,
                                           int32_t len) {
  bytes_ = bytes;
  base_ = off;
  end_ = off + len;

  // Determine if we need 16-bit or 32-bit offsets
  const int32_t bitsPerOffset = (len - LAST_LITERALS < (1 << 16)) ? 16 : 32;

  // Calculate number of leading zeros: 32 - numberOfLeadingZeros(bitsPerOffset - 1)
  int32_t bitsPerOffsetLog = 0;
  if (bitsPerOffset > 16) {
    bitsPerOffsetLog = 5;  // log2(32)
  } else {
    bitsPerOffsetLog = 4;  // log2(16)
  }

  hashLog_ = MEMORY_USAGE + 3 - bitsPerOffsetLog;

  const int32_t hashTableSize = 1 << hashLog_;

  if (bitsPerOffset > 16) {
    use32Bit_ = true;
    if (hashTable32_.size() < static_cast<size_t>(hashTableSize)) {
      hashTable32_.assign(hashTableSize, 0);
    }
    hashTable16_.clear();
  } else {
    use32Bit_ = false;
    if (hashTable16_.size() < static_cast<size_t>(hashTableSize)) {
      hashTable16_.assign(hashTableSize, 0);
    }
    hashTable32_.clear();
  }

  lastOff_ = off - 1;
}

void LZ4::FastCompressionHashTable::initDictionary(int32_t dictLen) {
  for (int32_t i = 0; i < dictLen; ++i) {
    const int32_t v = readInt(bytes_, base_ + i);
    const int32_t h = hash(v, hashLog_);

    if (use32Bit_) {
      hashTable32_[h] = i;
    } else {
      hashTable16_[h] = static_cast<int16_t>(i);
    }
  }
  lastOff_ += dictLen;
}

int32_t LZ4::FastCompressionHashTable::get(int32_t off) {
  assert(off > lastOff_);
  assert(off < end_);

  const int32_t v = readInt(bytes_, off);
  const int32_t h = hash(v, hashLog_);

  int32_t ref;
  if (use32Bit_) {
    ref = hashTable32_[h];
    hashTable32_[h] = off - base_;
  } else {
    ref = hashTable16_[h];
    hashTable16_[h] = static_cast<int16_t>(off - base_);
    ref = base_ + ref;
  }

  lastOff_ = off;

  if (ref < off && off - ref < MAX_DISTANCE && readInt(bytes_, ref) == v) {
    return ref;
  } else {
    return -1;
  }
}

int32_t LZ4::FastCompressionHashTable::previous(int32_t /*off*/) {
  return -1;  // FastCompressionHashTable doesn't support previous()
}

// ---------------------------------------------------------------------------
// Decompression
// ---------------------------------------------------------------------------

int LZ4::decompress(lucene::store::DataInput& compressed,
                    int decompressedLen,
                    uint8_t* dest,
                    int dOff) {
  const int destEnd = dOff + decompressedLen;

  do {
    // ------------------------------------------------------------------
    // Literals
    // ------------------------------------------------------------------
    const int token = static_cast<int>(compressed.readByte()) & 0xFF;
    int literalLen = token >> 4;

    if (literalLen != 0) {
      if (literalLen == 0x0F) {
        // Read extended length: accumulate 0xFF bytes, then the final byte.
        // Java:
        //   while ((len = compressed.readByte()) == (byte) 0xFF) literalLen += 0xFF;
        //   literalLen += len & 0xFF;
        uint8_t len;
        while ((len = compressed.readByte()) == static_cast<uint8_t>(0xFF)) {
          literalLen += 0xFF;
        }
        literalLen += static_cast<int>(len) & 0xFF;
      }
      compressed.readBytes(dest + dOff, static_cast<size_t>(literalLen));
      dOff += literalLen;
    }

    if (dOff >= destEnd) {
      break;
    }

    // ------------------------------------------------------------------
    // Match copy
    // ------------------------------------------------------------------
    // matchDec: back-reference distance.
    // Written by Lucene's DataOutput.writeShort (little-endian, Lucene 9.x), so
    // readShort() & 0xFFFF gives the correct unsigned 16-bit value.
    const int matchDec =
        static_cast<int>(compressed.readShort()) & 0xFFFF;
    assert(matchDec > 0);

    int matchLen = token & 0x0F;
    if (matchLen == 0x0F) {
      uint8_t len;
      while ((len = compressed.readByte()) == static_cast<uint8_t>(0xFF)) {
        matchLen += 0xFF;
      }
      matchLen += static_cast<int>(len) & 0xFF;
    }
    matchLen += MIN_MATCH;

    // Round up to the next multiple of 8 for the non-overlap fast path.
    const int fastLen = (matchLen + 7) & ~7;

    if (matchDec < matchLen || dOff + fastLen > destEnd) {
      // Overlapping back-reference or too close to the output end:
      // must copy byte-by-byte to handle the overlap correctly.
      const int end = dOff + matchLen;
      for (int ref = dOff - matchDec; dOff < end; ++ref, ++dOff) {
        dest[dOff] = dest[ref];
      }
    } else {
      // No overlap: bulk copy fastLen bytes, advance by matchLen.
      std::memmove(dest + dOff, dest + dOff - matchDec,
                   static_cast<size_t>(fastLen));
      dOff += matchLen;
    }
  } while (dOff < destEnd);

  return dOff;
}

// ---------------------------------------------------------------------------
// Compression
// ---------------------------------------------------------------------------

void LZ4::compress(const uint8_t* bytes, int32_t off, int32_t len,
                   lucene::store::DataOutput& out,
                   FastCompressionHashTable& ht) {
  compressWithDictionary(bytes, off, 0, len, out, ht);
}

void LZ4::compressWithDictionary(const uint8_t* bytes, int32_t dictOff,
                                  int32_t dictLen, int32_t len,
                                  lucene::store::DataOutput& out,
                                  FastCompressionHashTable& ht) {
  if (dictLen > MAX_DISTANCE) {
    throw lucene::IllegalArgumentException(
        "dictLen must not be greater than 64kB, but got " +
        std::to_string(dictLen));
  }

  const int32_t end = dictOff + dictLen + len;

  int32_t off = dictOff + dictLen;
  int32_t anchor = off;

  if (len > LAST_LITERALS + MIN_MATCH) {
    const int32_t limit = end - LAST_LITERALS;
    const int32_t matchLimit = limit - MIN_MATCH;

    ht.reset(bytes, dictOff, dictLen + len);
    ht.initDictionary(dictLen);

    while (off <= limit) {
      // Find a match
      int32_t ref = -1;
      while (true) {
        if (off >= matchLimit) {
          break;  // Break inner loop to exit outer while
        }
        ref = ht.get(off);
        if (ref != -1) {
          assert(ref >= dictOff && ref < off);
          assert(readInt(bytes, ref) == readInt(bytes, off));
          break;  // Found a match, break inner loop
        }
        ++off;
      }

      // If we found a match (ref != -1), process it
      if (ref != -1) {
        // Compute match length
        int32_t matchLen =
            MIN_MATCH + commonBytes(bytes, ref + MIN_MATCH, off + MIN_MATCH, limit);

        // Try to find a better match (FastCompressionHashTable has no previous(),
        // so we skip the loop that searches for better matches)

        encodeSequence(bytes, anchor, ref, off, matchLen, out);
        off += matchLen;
        anchor = off;
      } else {
        // No match found (off >= matchLimit), exit outer loop
        break;
      }
    }
  }

  // Encode last literals
  const int32_t literalLen = end - anchor;
  assert(literalLen >= LAST_LITERALS || literalLen == len);
  encodeLastLiterals(bytes, anchor, end - anchor, out);
}

}  // namespace lucene::codecs::lucene90::compressing
