#include "ByteBlockPool.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <memory>
#include <utility>

namespace lucene::util {

// Slice level tables — mirrors Java ByteBlockPool constants exactly.
// LEVEL_SIZE_ARRAY[level] = total bytes per slice at that level
//   (includes 1 sentinel byte at the end and 4 forwarding bytes near the end).
// NEXT_LEVEL_ARRAY[level] = the level a slice grows to when full.
const int ByteBlockPool::LEVEL_SIZE_ARRAY[10] = {5, 14, 20, 30, 40, 40, 80, 80, 120, 200};
const int ByteBlockPool::NEXT_LEVEL_ARRAY[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 9};

ByteBlockPool::ByteBlockPool(std::shared_ptr<Allocator> allocator)
    : allocator_(std::move(allocator)) {}

void ByteBlockPool::nextBuffer() {
  buffers.push_back(allocator_->getByteBlock());
  bufferUpto_++;
  buffer = buffers[bufferUpto_].data();
  byteUpto = 0;
  byteOffset += BYTE_BLOCK_SIZE;
}

void ByteBlockPool::append(uint8_t b) {
  if (byteUpto >= BYTE_BLOCK_SIZE) nextBuffer();
  buffer[byteUpto++] = b;
}

void ByteBlockPool::appendBytes(const uint8_t* src, size_t len) {
  while (len > 0) {
    if (byteUpto >= BYTE_BLOCK_SIZE) nextBuffer();
    size_t room = static_cast<size_t>(BYTE_BLOCK_SIZE - byteUpto);
    size_t chunk = std::min(room, len);
    std::memcpy(buffer + byteUpto, src, chunk);
    byteUpto += static_cast<int>(chunk);
    src += chunk;
    len -= chunk;
  }
}

uint8_t ByteBlockPool::read(size_t pos) const {
  size_t buf = pos >> BYTE_BLOCK_SHIFT;
  size_t off = pos & BYTE_BLOCK_MASK;
  return buffers[buf][off];
}

void ByteBlockPool::reset(bool zeroFillBuffers, bool reuseFirst) {
  if (bufferUpto_ != -1) {
    if (zeroFillBuffers) {
      for (int i = 0; i <= bufferUpto_; i++) {
        std::memset(buffers[i].data(), 0, BYTE_BLOCK_SIZE);
      }
    }
    if (reuseFirst && !buffers.empty()) {
      buffers.resize(1);
      bufferUpto_ = 0;
      buffer = buffers[0].data();
      byteUpto = 0;
      byteOffset = 0;
    } else {
      buffers.clear();
      bufferUpto_ = -1;
      buffer = nullptr;
      byteUpto = BYTE_BLOCK_SIZE;
      byteOffset = static_cast<int64_t>(-BYTE_BLOCK_SIZE);
    }
  }
}

// ---------------------------------------------------------------------------
// Slice-writer API
// ---------------------------------------------------------------------------

// Returns the LOCAL offset within the current buffer (NOT absolute).
// The caller is responsible for adding byteOffset to get an absolute address.
int32_t ByteBlockPool::newSlice(int32_t size) {
  if (byteUpto > BYTE_BLOCK_SIZE - size) {
    nextBuffer();
  }
  const int32_t upto = byteUpto;
  byteUpto += size;
  // Sentinel byte at the last position of the slice, encoding level 0.
  buffer[byteUpto - 1] = 16;
  return upto;
}

// ---------------------------------------------------------------------------
// allocKnownSizeSlice — the heart of the slice-chain machinery.
//
// Called when writeByte/writeBytes hits a non-zero byte (the sentinel).
//
// Java algorithm (ByteBlockPool.java lines 251-279):
//   1. Read current level from sentinel byte (`slice[upto] & 15`)
//   2. Read 3 carry-forward bytes at slice[upto-3..upto-1] (data that was
//      written AFTER position 0 of this slice, which is about to be overwritten
//      by the forwarding address)
//   3. Allocate next slice in the pool
//   4. Copy those 3 carry-forward bytes to the start of the new slice
//   5. Write the absolute forwarding address as a 4-byte LE int at slice[upto-3]
//      (overwrites positions upto-3 .. upto)
//   6. Write the new end-of-slice sentinel
//   7. Return: ((newUpto + 3) << 8) | (newSize - 3)
//      — i.e., the new WRITE position starts at newUpto+3 (after the copied bytes)
//
// allocSlice just calls allocKnownSizeSlice and returns (result >> 8).
// ---------------------------------------------------------------------------

int32_t ByteBlockPool::allocKnownSizeSlice(uint8_t* slice, int32_t upto) {
  const int level    = slice[upto] & 15;
  const int newLevel = NEXT_LEVEL_ARRAY[level];
  const int newSize  = LEVEL_SIZE_ARRAY[newLevel];

  // Allocate the next slice.
  if (byteUpto > BYTE_BLOCK_SIZE - newSize) {
    nextBuffer();
  }

  const int32_t newUpto = byteUpto;
  const int32_t offset  = newUpto + static_cast<int32_t>(byteOffset);  // absolute address
  byteUpto += newSize;

  // Read 3 carry-forward bytes from slice[upto-3..upto-1].
  // (Java reads them as a 4-byte LE int then masks off the high byte.)
  const uint8_t c0 = slice[upto - 3];
  const uint8_t c1 = slice[upto - 2];
  const uint8_t c2 = slice[upto - 1];

  // Copy those 3 bytes to the start of the new slice.
  // (Java asserts buffer[newUpto+3] == 0, then writes 4 bytes with VarHandle.)
  assert(buffer[newUpto + 3] == 0 && "new slice position +3 must be zero");
  buffer[newUpto + 0] = c0;
  buffer[newUpto + 1] = c1;
  buffer[newUpto + 2] = c2;
  buffer[newUpto + 3] = 0;   // high byte of the 4-byte copy — always 0

  // Write the 4-byte LE forwarding address at slice[upto-3].
  slice[upto - 3] = static_cast<uint8_t>(offset & 0xFF);
  slice[upto - 2] = static_cast<uint8_t>((offset >>  8) & 0xFF);
  slice[upto - 1] = static_cast<uint8_t>((offset >> 16) & 0xFF);
  slice[upto]     = static_cast<uint8_t>((offset >> 24) & 0xFF);

  // New end-of-slice sentinel.
  buffer[byteUpto - 1] = static_cast<uint8_t>(16 | newLevel);

  // Return packed: upper 24 bits = new write position (newUpto+3),
  // lower 8 bits = usable bytes in new slice (newSize - 3).
  return ((newUpto + 3) << 8) | (newSize - 3);
}

int32_t ByteBlockPool::allocSlice(uint8_t* slice, int32_t upto) {
  return allocKnownSizeSlice(slice, upto) >> 8;
}

}  // namespace lucene::util
