// Ported from Lucene 9.7.0 PForUtil.java (Phase 2 Task 12)

#include "PForUtil.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>

#include "../../util/packed/PackedInts.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// IDENTITY_PLUS_ONE[i] == i + 1 (static, initialised once)
// ---------------------------------------------------------------------------

static int64_t s_identityPlusOne[ForUtil::BLOCK_SIZE];

// Simple static initialiser using a constructor-less approach.
namespace {
struct IdentityInit {
  IdentityInit() {
    for (int i = 0; i < ForUtil::BLOCK_SIZE; ++i) {
      s_identityPlusOne[i] = i + 1;
    }
  }
} g_identityInit;
}  // namespace

static constexpr int HALF_BLOCK_SIZE = ForUtil::BLOCK_SIZE / 2;

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

PForUtil::PForUtil(ForUtil& forUtil) : forUtil_(forUtil) {
  assert(ForUtil::BLOCK_SIZE <= 256 &&
         "blocksize must fit in one byte");
}

// ---------------------------------------------------------------------------
// allEqual
// ---------------------------------------------------------------------------

bool PForUtil::allEqual(const int64_t* longs) {
  for (int i = 1; i < ForUtil::BLOCK_SIZE; ++i) {
    if (longs[i] != longs[0]) return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// encode
// ---------------------------------------------------------------------------

/*
 * Port of Java PForUtil.encode():
 *
 * 1. Find the top MAX_EXCEPTIONS+1 values using a min-heap of size MAX_EXCEPTIONS+1.
 * 2. Compute patchedBitsRequired = max(bitsRequired(topValue), maxBitsRequired - 8).
 *    topValue is the (MAX_EXCEPTIONS+1)-th largest value — the largest that must
 *    be representable without patching.
 * 3. Count numExceptions = number of values among the top MAX_EXCEPTIONS that
 *    exceed maxUnpatchedValue = (1 << patchedBitsRequired) - 1.
 * 4. For each exception: record its position + high bits, then mask it down.
 * 5. If allEqual after masking and maxBitsRequired <= 8: write header with
 *    bpv=0 and a VLong for the common value.
 * 6. Otherwise write token byte (numExceptions<<5 | patchedBitsRequired) then
 *    ForUtil::encode the (patched) values, then the exception bytes.
 */
void PForUtil::encode(int64_t* longs, lucene::store::DataOutput& out) {
  // --- Step 1: find the top MAX_EXCEPTIONS+1 values using a simple min-heap.
  // Java uses LongHeap(MAX_EXCEPTIONS+1) — a min-heap of size 8.
  // We replicate the same logic with a fixed-size array.
  const int heapSize = MAX_EXCEPTIONS + 1;  // 8

  // Build initial heap of first heapSize values (min-heap property).
  int64_t heap[MAX_EXCEPTIONS + 1];
  for (int i = 0; i < heapSize; ++i) {
    heap[i] = longs[i];
  }
  // Heapify (build min-heap bottom-up)
  for (int i = heapSize / 2 - 1; i >= 0; --i) {
    int cur = i;
    while (true) {
      int left  = 2 * cur + 1;
      int right = 2 * cur + 2;
      int smallest = cur;
      if (left  < heapSize && heap[left]  < heap[smallest]) smallest = left;
      if (right < heapSize && heap[right] < heap[smallest]) smallest = right;
      if (smallest == cur) break;
      std::swap(heap[cur], heap[smallest]);
      cur = smallest;
    }
  }

  // Process rest of values: if larger than current min, replace min and sift down.
  auto siftDown = [&](int64_t* h, int sz, int root) {
    while (true) {
      int left  = 2 * root + 1;
      int right = 2 * root + 2;
      int smallest = root;
      if (left  < sz && h[left]  < h[smallest]) smallest = left;
      if (right < sz && h[right] < h[smallest]) smallest = right;
      if (smallest == root) break;
      std::swap(h[root], h[smallest]);
      root = smallest;
    }
  };

  // heap[0] is the minimum = topValue (the value that needs NO patching)
  for (int i = heapSize; i < ForUtil::BLOCK_SIZE; ++i) {
    if (longs[i] > heap[0]) {
      heap[0] = longs[i];
      siftDown(heap, heapSize, 0);
    }
  }

  // topValue = heap[0] = smallest of the top-8 values
  // (Java: topValue = top.top(), i.e. minimum of the heap)
  const int64_t topValue = heap[0];

  // max over all heap entries
  int64_t maxVal = 0;
  for (int i = 0; i < heapSize; ++i) {
    if (heap[i] > maxVal) maxVal = heap[i];
  }

  const int maxBitsRequired = lucene::util::packed::PackedInts::bitsRequired(maxVal);
  const int patchedBitsRequired =
      std::max(lucene::util::packed::PackedInts::bitsRequired(topValue),
               maxBitsRequired - 8);

  int numExceptions = 0;
  const int64_t maxUnpatchedValue = (INT64_C(1) << patchedBitsRequired) - 1;

  // Count exceptions: values (among top heapSize entries) exceeding maxUnpatchedValue,
  // excluding the topValue entry itself (heap[0]).
  // Java: "for (int i = 2; i <= top.size(); ++i) if (top.get(i) > maxUnpatchedValue)"
  // LongHeap is 1-indexed; top.get(1) = minimum = topValue, so we skip it.
  for (int i = 1; i < heapSize; ++i) {
    if (heap[i] > maxUnpatchedValue) {
      numExceptions++;
    }
  }

  // Build exceptions buffer (position + high bits) and mask values in-place.
  uint8_t exceptions[MAX_EXCEPTIONS * 2];
  if (numExceptions > 0) {
    int exceptionCount = 0;
    for (int i = 0; i < ForUtil::BLOCK_SIZE; ++i) {
      if (longs[i] > maxUnpatchedValue) {
        exceptions[exceptionCount * 2]     = static_cast<uint8_t>(i);
        exceptions[exceptionCount * 2 + 1] =
            static_cast<uint8_t>(longs[i] >> patchedBitsRequired);
        longs[i] &= maxUnpatchedValue;
        exceptionCount++;
      }
    }
    assert(exceptionCount == numExceptions);
  }

  if (allEqual(longs) && maxBitsRequired <= 8) {
    // Special case: all equal + fits in 8 bits — use bpv=0 + VLong.
    // Adjust exception high bytes to full values (shift back).
    for (int i = 0; i < numExceptions; ++i) {
      exceptions[2 * i + 1] =
          static_cast<uint8_t>(
              static_cast<uint64_t>(exceptions[2 * i + 1]) << patchedBitsRequired);
    }
    out.writeByte(static_cast<uint8_t>(numExceptions << 5));
    out.writeVLong(longs[0]);
  } else {
    const int token = (numExceptions << 5) | patchedBitsRequired;
    out.writeByte(static_cast<uint8_t>(token));
    forUtil_.encode(longs, patchedBitsRequired, out);
  }
  out.writeBytes(exceptions, static_cast<size_t>(numExceptions) * 2);
}

// ---------------------------------------------------------------------------
// decode
// ---------------------------------------------------------------------------

void PForUtil::decode(lucene::store::DataInput& in, int64_t* longs) {
  const int token        = static_cast<int>(in.readByte()) & 0xFF;
  const int bitsPerValue = token & 0x1f;
  const int numExceptions = token >> 5;

  if (bitsPerValue == 0) {
    const int64_t val = in.readVLong();
    std::fill(longs, longs + ForUtil::BLOCK_SIZE, val);
  } else {
    forUtil_.decode(bitsPerValue, in, longs);
  }

  for (int i = 0; i < numExceptions; ++i) {
    const int     pos       = static_cast<int>(in.readByte()) & 0xFF;
    const int64_t highBits  = static_cast<int64_t>(in.readByte()) & 0xFF;
    longs[pos] |= highBits << bitsPerValue;
  }
}

// ---------------------------------------------------------------------------
// decodeAndPrefixSum
// ---------------------------------------------------------------------------

void PForUtil::decodeAndPrefixSum(lucene::store::DataInput& in, int64_t base,
                                  int64_t* longs) {
  const int token        = static_cast<int>(in.readByte()) & 0xFF;
  const int bitsPerValue = token & 0x1f;
  const int numExceptions = token >> 5;

  if (numExceptions == 0) {
    if (bitsPerValue == 0) {
      const int64_t val = in.readVLong();
      if (val == 1) {
        prefixSumOfOnes(longs, base);
      } else {
        prefixSumOf(longs, base, val);
      }
    } else {
      forUtil_.decodeTo32(bitsPerValue, in, longs);
      prefixSum32(longs, base);
    }
  } else {
    if (bitsPerValue == 0) {
      fillSameValue32(longs, in.readVLong());
    } else {
      forUtil_.decodeTo32(bitsPerValue, in, longs);
    }
    applyExceptions32(bitsPerValue, numExceptions, in, longs);
    prefixSum32(longs, base);
  }
}

// ---------------------------------------------------------------------------
// skip
// ---------------------------------------------------------------------------

void PForUtil::skip(lucene::store::DataInput& in) {
  const int token        = static_cast<int>(in.readByte()) & 0xFF;
  const int bitsPerValue = token & 0x1f;
  const int numExceptions = token >> 5;

  if (bitsPerValue == 0) {
    in.readVLong();
    in.skipBytes(static_cast<size_t>(numExceptions) * 2);
  } else {
    in.skipBytes(static_cast<size_t>(forUtil_.numBytes(bitsPerValue)) +
                 static_cast<size_t>(numExceptions) * 2);
  }
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

// static
void PForUtil::prefixSumOfOnes(int64_t* longs, int64_t base) {
  std::memcpy(longs, s_identityPlusOne,
              static_cast<size_t>(ForUtil::BLOCK_SIZE) * sizeof(int64_t));
  for (int i = 0; i < ForUtil::BLOCK_SIZE; ++i) {
    longs[i] += base;
  }
}

// static
void PForUtil::prefixSumOf(int64_t* longs, int64_t base, int64_t val) {
  for (int i = 0; i < ForUtil::BLOCK_SIZE; ++i) {
    longs[i] = static_cast<int64_t>(i + 1) * val + base;
  }
}

// static
void PForUtil::fillSameValue32(int64_t* longs, int64_t val) {
  const int64_t token = (val << 32) | (val & INT64_C(0xFFFFFFFF));
  std::fill(longs, longs + HALF_BLOCK_SIZE, token);
}

void PForUtil::applyExceptions32(int bitsPerValue, int numExceptions,
                                  lucene::store::DataInput& in, int64_t* longs) {
  in.readBytes(exceptionBuff_, static_cast<size_t>(numExceptions) * 2);
  for (int i = 0; i < numExceptions; ++i) {
    const int     exceptionPos = static_cast<int>(exceptionBuff_[i * 2]) & 0xFF;
    const int64_t exception    = static_cast<int64_t>(exceptionBuff_[i * 2 + 1]) & 0xFF;
    const int     idx          = exceptionPos & 0x3f;   // mod 64
    const int     shift        = bitsPerValue + ((1 ^ (exceptionPos >> 6)) << 5);
    longs[idx] |= exception << shift;
  }
}

// static
void PForUtil::prefixSum32(int64_t* longs, int64_t base) {
  longs[0] += base << 32;
  innerPrefixSum32(longs);
  expand32(longs);
  const int64_t l = longs[HALF_BLOCK_SIZE - 1];
  for (int i = HALF_BLOCK_SIZE; i < ForUtil::BLOCK_SIZE; ++i) {
    longs[i] += l;
  }
}

// static
void PForUtil::expand32(int64_t* longs) {
  for (int i = 0; i < 64; ++i) {
    const int64_t l = longs[i];
    longs[i]      = l >> 32;
    longs[64 + i] = l & INT64_C(0xFFFFFFFF);
  }
}

// static — unrolled inner prefix sum over 64 packed longs
void PForUtil::innerPrefixSum32(int64_t* longs) {
  longs[1]  += longs[0];
  longs[2]  += longs[1];
  longs[3]  += longs[2];
  longs[4]  += longs[3];
  longs[5]  += longs[4];
  longs[6]  += longs[5];
  longs[7]  += longs[6];
  longs[8]  += longs[7];
  longs[9]  += longs[8];
  longs[10] += longs[9];
  longs[11] += longs[10];
  longs[12] += longs[11];
  longs[13] += longs[12];
  longs[14] += longs[13];
  longs[15] += longs[14];
  longs[16] += longs[15];
  longs[17] += longs[16];
  longs[18] += longs[17];
  longs[19] += longs[18];
  longs[20] += longs[19];
  longs[21] += longs[20];
  longs[22] += longs[21];
  longs[23] += longs[22];
  longs[24] += longs[23];
  longs[25] += longs[24];
  longs[26] += longs[25];
  longs[27] += longs[26];
  longs[28] += longs[27];
  longs[29] += longs[28];
  longs[30] += longs[29];
  longs[31] += longs[30];
  longs[32] += longs[31];
  longs[33] += longs[32];
  longs[34] += longs[33];
  longs[35] += longs[34];
  longs[36] += longs[35];
  longs[37] += longs[36];
  longs[38] += longs[37];
  longs[39] += longs[38];
  longs[40] += longs[39];
  longs[41] += longs[40];
  longs[42] += longs[41];
  longs[43] += longs[42];
  longs[44] += longs[43];
  longs[45] += longs[44];
  longs[46] += longs[45];
  longs[47] += longs[46];
  longs[48] += longs[47];
  longs[49] += longs[48];
  longs[50] += longs[49];
  longs[51] += longs[50];
  longs[52] += longs[51];
  longs[53] += longs[52];
  longs[54] += longs[53];
  longs[55] += longs[54];
  longs[56] += longs[55];
  longs[57] += longs[56];
  longs[58] += longs[57];
  longs[59] += longs[58];
  longs[60] += longs[59];
  longs[61] += longs[60];
  longs[62] += longs[61];
  longs[63] += longs[62];
}

}  // namespace lucene::codecs::lucene90
