#include "ByteSliceReader.hpp"

#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>

namespace lucene::index {

// ---------------------------------------------------------------------------
// init
// ---------------------------------------------------------------------------

void ByteSliceReader::init(const lucene::util::ByteBlockPool& pool,
                            int32_t startIndex,
                            int32_t endIndex) {
  assert(endIndex - startIndex >= 0);
  assert(startIndex >= 0);
  assert(endIndex >= 0);

  pool_      = &pool;
  endIndex_  = endIndex;
  level_     = 0;

  bufferUpto_  = startIndex / lucene::util::ByteBlockPool::BYTE_BLOCK_SIZE;
  bufferOffset_ = bufferUpto_ * lucene::util::ByteBlockPool::BYTE_BLOCK_SIZE;
  buffer_      = pool_->buffers[bufferUpto_].data();
  upto_        = startIndex & lucene::util::ByteBlockPool::BYTE_BLOCK_MASK;

  const int32_t firstSize = lucene::util::ByteBlockPool::LEVEL_SIZE_ARRAY[0];

  if (startIndex + firstSize >= endIndex) {
    // Only one slice to read.
    limit_ = endIndex & lucene::util::ByteBlockPool::BYTE_BLOCK_MASK;
  } else {
    // Multiple slices: limit_ stops 4 bytes before the end (forwarding address).
    limit_ = upto_ + firstSize - 4;
  }
}

// ---------------------------------------------------------------------------
// eof
// ---------------------------------------------------------------------------

bool ByteSliceReader::eof() const {
  assert(upto_ + bufferOffset_ <= endIndex_);
  return upto_ + bufferOffset_ == endIndex_;
}

// ---------------------------------------------------------------------------
// nextSlice — follow the forwarding address at buffer_[limit_]
// ---------------------------------------------------------------------------

void ByteSliceReader::nextSlice() {
  // Read 4-byte little-endian forwarding address at buffer_[limit_].
  const int32_t nextIndex =
      static_cast<int32_t>(static_cast<uint32_t>(buffer_[limit_]) |
                            (static_cast<uint32_t>(buffer_[limit_ + 1]) << 8) |
                            (static_cast<uint32_t>(buffer_[limit_ + 2]) << 16) |
                            (static_cast<uint32_t>(buffer_[limit_ + 3]) << 24));

  level_ = lucene::util::ByteBlockPool::NEXT_LEVEL_ARRAY[level_];
  const int32_t newSize = lucene::util::ByteBlockPool::LEVEL_SIZE_ARRAY[level_];

  bufferUpto_   = nextIndex / lucene::util::ByteBlockPool::BYTE_BLOCK_SIZE;
  bufferOffset_ = bufferUpto_ * lucene::util::ByteBlockPool::BYTE_BLOCK_SIZE;
  buffer_       = pool_->buffers[bufferUpto_].data();
  upto_         = nextIndex & lucene::util::ByteBlockPool::BYTE_BLOCK_MASK;

  if (nextIndex + newSize >= endIndex_) {
    // Final slice.
    assert(endIndex_ - nextIndex > 0);
    limit_ = endIndex_ - bufferOffset_;
  } else {
    // Not the final slice — subtract 4 for the forwarding address.
    limit_ = upto_ + newSize - 4;
  }
}

// ---------------------------------------------------------------------------
// DataInput overrides
// ---------------------------------------------------------------------------

uint8_t ByteSliceReader::readByte() {
  assert(!eof());
  assert(upto_ <= limit_);
  if (upto_ == limit_) nextSlice();
  return buffer_[upto_++];
}

void ByteSliceReader::readBytes(uint8_t* dst, size_t len) {
  while (len > 0) {
    const int32_t numLeft = limit_ - upto_;
    if (static_cast<int32_t>(len) <= numLeft) {
      // All remaining bytes fit in the current slice.
      std::memcpy(dst, buffer_ + upto_, len);
      upto_ += static_cast<int32_t>(len);
      break;
    } else {
      // Read until end of this slice.
      std::memcpy(dst, buffer_ + upto_, static_cast<size_t>(numLeft));
      dst += numLeft;
      len -= static_cast<size_t>(numLeft);
      nextSlice();
    }
  }
}

void ByteSliceReader::skipBytes(size_t numBytes) {
  while (numBytes > 0) {
    const int32_t numLeft = limit_ - upto_;
    if (static_cast<int32_t>(numBytes) <= numLeft) {
      upto_ += static_cast<int32_t>(numBytes);
      break;
    } else {
      numBytes -= static_cast<size_t>(numLeft);
      nextSlice();
    }
  }
}

std::shared_ptr<lucene::store::DataInput> ByteSliceReader::clone() const {
  auto copy = std::make_shared<ByteSliceReader>(*this);
  return copy;
}

}  // namespace lucene::index
