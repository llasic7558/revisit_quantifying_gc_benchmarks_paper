// C++ port of org.apache.lucene.codecs.lucene90.compressing.StoredFieldsInts
// (Lucene 9.7.0).
// Phase 2 Task 23.
// Phase 4 Task 11: added writeInts + private helpers.

#include "StoredFieldsInts.hpp"

#include <cstdint>
#include <stdexcept>

#include "../../../store/DataOutput.hpp"

namespace lucene::codecs::lucene90::compressing {

// ---------------------------------------------------------------------------
// readInts — dispatch on bpv byte
// ---------------------------------------------------------------------------

void StoredFieldsInts::readInts(lucene::store::DataInput& in,
                                 int count,
                                 std::vector<int64_t>& values,
                                 int offset) {
  const int bpv = static_cast<uint8_t>(in.readByte());
  switch (bpv) {
    case 0: {
      // all equal: single VInt
      const int64_t v = static_cast<int64_t>(static_cast<uint32_t>(in.readVInt()));
      for (int i = offset; i < offset + count; ++i) {
        values[i] = v;
      }
      break;
    }
    case 8:
      readInts8(in, count, values, offset);
      break;
    case 16:
      readInts16(in, count, values, offset);
      break;
    case 32:
      readInts32(in, count, values, offset);
      break;
    default:
      throw std::runtime_error(
          std::string("StoredFieldsInts: unsupported bpv=") + std::to_string(bpv));
  }
}

// ---------------------------------------------------------------------------
// readInts8 — 8 values packed into one int64 (big-endian bytes)
// ---------------------------------------------------------------------------

void StoredFieldsInts::readInts8(lucene::store::DataInput& in,
                                  int count,
                                  std::vector<int64_t>& values,
                                  int offset) {
  int k = 0;
  // Process full blocks of BLOCK_SIZE (128) at a time:
  // 128 values × 8bpv = 128 bytes = 16 int64_t longs.
  for (; k <= count - BLOCK_SIZE; k += BLOCK_SIZE) {
    const int step = offset + k;
    // Read 16 longs in place into values[step .. step+15]
    in.readLongs(reinterpret_cast<int64_t*>(values.data() + step), 0, 16);
    for (int i = 0; i < 16; ++i) {
      const int64_t l = values[step + i];
      values[step +        i] = (l >> 56) & 0xFFL;
      values[step + 16  + i] = (l >> 48) & 0xFFL;
      values[step + 32  + i] = (l >> 40) & 0xFFL;
      values[step + 48  + i] = (l >> 32) & 0xFFL;
      values[step + 64  + i] = (l >> 24) & 0xFFL;
      values[step + 80  + i] = (l >> 16) & 0xFFL;
      values[step + 96  + i] = (l >>  8) & 0xFFL;
      values[step + 112 + i] = l         & 0xFFL;
    }
  }
  for (; k < count; ++k) {
    values[offset + k] = static_cast<int64_t>(static_cast<uint8_t>(in.readByte()));
  }
}

// ---------------------------------------------------------------------------
// readInts16 — 4 values packed into one int64 (big-endian shorts)
// ---------------------------------------------------------------------------

void StoredFieldsInts::readInts16(lucene::store::DataInput& in,
                                   int count,
                                   std::vector<int64_t>& values,
                                   int offset) {
  int k = 0;
  // 128 values × 16bpv = 256 bytes = 32 int64_t longs.
  for (; k <= count - BLOCK_SIZE; k += BLOCK_SIZE) {
    const int step = offset + k;
    in.readLongs(reinterpret_cast<int64_t*>(values.data() + step), 0, 32);
    for (int i = 0; i < 32; ++i) {
      const int64_t l = values[step + i];
      values[step +      i] = (l >> 48) & 0xFFFFL;
      values[step + 32 + i] = (l >> 32) & 0xFFFFL;
      values[step + 64 + i] = (l >> 16) & 0xFFFFL;
      values[step + 96 + i] = l         & 0xFFFFL;
    }
  }
  for (; k < count; ++k) {
    // readShort returns signed int16; treat as unsigned
    values[offset + k] = static_cast<int64_t>(static_cast<uint16_t>(in.readShort()));
  }
}

// ---------------------------------------------------------------------------
// readInts32 — 2 values packed into one int64 (big-endian ints)
// ---------------------------------------------------------------------------

void StoredFieldsInts::readInts32(lucene::store::DataInput& in,
                                   int count,
                                   std::vector<int64_t>& values,
                                   int offset) {
  int k = 0;
  // 128 values × 32bpv = 512 bytes = 64 int64_t longs.
  for (; k <= count - BLOCK_SIZE; k += BLOCK_SIZE) {
    const int step = offset + k;
    in.readLongs(reinterpret_cast<int64_t*>(values.data() + step), 0, 64);
    for (int i = 0; i < 64; ++i) {
      const int64_t l = values[step + i];
      values[step +      i] = static_cast<int64_t>(static_cast<uint64_t>(l) >> 32);
      values[step + 64 + i] = l & 0xFFFFFFFFL;
    }
  }
  for (; k < count; ++k) {
    // readInt() is big-endian signed; store as unsigned 32-bit in int64_t
    values[offset + k] = static_cast<int64_t>(static_cast<uint32_t>(in.readInt()));
  }
}

// ---------------------------------------------------------------------------
// writeInts — select encoding based on max value
// ---------------------------------------------------------------------------

void StoredFieldsInts::writeInts(const int32_t* values, int start, int count,
                                  lucene::store::DataOutput& out) {
  // Check if all values are equal
  bool allEqual = true;
  for (int i = 1; i < count; ++i) {
    if (values[start + i] != values[start]) {
      allEqual = false;
      break;
    }
  }
  if (allEqual) {
    out.writeByte(static_cast<uint8_t>(0));
    out.writeVInt(values[start]);
    return;
  }
  // Find max (treat each int32_t as unsigned)
  uint64_t maxVal = 0;
  for (int i = 0; i < count; ++i) {
    maxVal |= static_cast<uint64_t>(static_cast<uint32_t>(values[start + i]));
  }
  if (maxVal <= 0xffu) {
    out.writeByte(static_cast<uint8_t>(8));
    writeInts8(out, count, values, start);
  } else if (maxVal <= 0xffffu) {
    out.writeByte(static_cast<uint8_t>(16));
    writeInts16(out, count, values, start);
  } else {
    out.writeByte(static_cast<uint8_t>(32));
    writeInts32(out, count, values, start);
  }
}

// ---------------------------------------------------------------------------
// writeInts8 — pack 8 bytes per int64 (big-endian)
// ---------------------------------------------------------------------------

void StoredFieldsInts::writeInts8(lucene::store::DataOutput& out,
                                   int count, const int32_t* values, int offset) {
  int k = 0;
  for (; k < count - BLOCK_SIZE_MINUS_ONE; k += BLOCK_SIZE) {
    int step = offset + k;
    for (int i = 0; i < 16; ++i) {
      int64_t l =
          (static_cast<int64_t>(values[step + i])        << 56) |
          (static_cast<int64_t>(values[step + 16 + i])   << 48) |
          (static_cast<int64_t>(values[step + 32 + i])   << 40) |
          (static_cast<int64_t>(values[step + 48 + i])   << 32) |
          (static_cast<int64_t>(values[step + 64 + i])   << 24) |
          (static_cast<int64_t>(values[step + 80 + i])   << 16) |
          (static_cast<int64_t>(values[step + 96 + i])   <<  8) |
           static_cast<int64_t>(values[step + 112 + i]);
      out.writeLong(l);
    }
  }
  for (; k < count; ++k) {
    out.writeByte(static_cast<uint8_t>(values[offset + k]));
  }
}

// ---------------------------------------------------------------------------
// writeInts16 — pack 4 shorts per int64 (big-endian)
// ---------------------------------------------------------------------------

void StoredFieldsInts::writeInts16(lucene::store::DataOutput& out,
                                    int count, const int32_t* values, int offset) {
  int k = 0;
  for (; k < count - BLOCK_SIZE_MINUS_ONE; k += BLOCK_SIZE) {
    int step = offset + k;
    for (int i = 0; i < 32; ++i) {
      int64_t l =
          (static_cast<int64_t>(values[step + i])        << 48) |
          (static_cast<int64_t>(values[step + 32 + i])   << 32) |
          (static_cast<int64_t>(values[step + 64 + i])   << 16) |
           static_cast<int64_t>(values[step + 96 + i]);
      out.writeLong(l);
    }
  }
  for (; k < count; ++k) {
    out.writeShort(static_cast<int16_t>(values[offset + k]));
  }
}

// ---------------------------------------------------------------------------
// writeInts32 — pack 2 ints per int64 (big-endian)
// ---------------------------------------------------------------------------

void StoredFieldsInts::writeInts32(lucene::store::DataOutput& out,
                                    int count, const int32_t* values, int offset) {
  int k = 0;
  for (; k < count - BLOCK_SIZE_MINUS_ONE; k += BLOCK_SIZE) {
    int step = offset + k;
    for (int i = 0; i < 64; ++i) {
      int64_t l =
          (static_cast<int64_t>(values[step + i])      << 32) |
           static_cast<int64_t>(static_cast<uint32_t>(values[step + 64 + i]));
      out.writeLong(l);
    }
  }
  for (; k < count; ++k) {
    out.writeInt(values[offset + k]);
  }
}

}  // namespace lucene::codecs::lucene90::compressing
