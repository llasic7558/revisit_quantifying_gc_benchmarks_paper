// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/BytesStore.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "BytesStore.hpp"
#include "ForwardBytesReader.hpp"
#include "ReverseBytesReader.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace lucene::util::fst {

// ---------------------------------------------------------------------------
// Multi-block forward reader (BytesStore has > 1 block)
// ---------------------------------------------------------------------------

class MultiBlockForwardReader final : public BytesReader {
 public:
  MultiBlockForwardReader(const std::vector<std::vector<uint8_t>>& blocks,
                          int blockBits, int blockSize)
      : blocks_(blocks),
        blockBits_(blockBits),
        blockSize_(blockSize),
        current_(nullptr),
        nextBuffer_(0),
        nextRead_(blockSize) {}  // force load on first readByte

  uint8_t readByte() override {
    if (nextRead_ == blockSize_) {
      current_ = blocks_[nextBuffer_++].data();
      nextRead_ = 0;
    }
    return current_[nextRead_++];
  }

  void readBytes(uint8_t* dst, size_t len) override {
    while (len > 0) {
      int chunkLeft = blockSize_ - nextRead_;
      if (static_cast<int>(len) <= chunkLeft) {
        std::memcpy(dst, current_ + nextRead_, len);
        nextRead_ += static_cast<int>(len);
        break;
      } else {
        if (chunkLeft > 0) {
          std::memcpy(dst, current_ + nextRead_, chunkLeft);
          dst += chunkLeft;
          len -= chunkLeft;
        }
        current_ = blocks_[nextBuffer_++].data();
        nextRead_ = 0;
      }
    }
  }

  void skipBytes(size_t count) override {
    setPosition(getPosition() + static_cast<int64_t>(count));
  }

  int64_t getPosition() const override {
    return (static_cast<int64_t>(nextBuffer_) - 1) * blockSize_ + nextRead_;
  }

  void setPosition(int64_t pos) override {
    int bufferIndex = static_cast<int>(pos >> blockBits_);
    if (nextBuffer_ != bufferIndex + 1) {
      nextBuffer_ = bufferIndex + 1;
      current_ = blocks_[bufferIndex].data();
    }
    nextRead_ = static_cast<int>(pos & (blockSize_ - 1));
    assert(getPosition() == pos);
  }

  bool reversed() const override { return false; }

  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<MultiBlockForwardReader>(blocks_, blockBits_, blockSize_);
    c->nextBuffer_ = nextBuffer_;
    c->nextRead_ = nextRead_;
    c->current_ = current_;
    return c;
  }

 private:
  const std::vector<std::vector<uint8_t>>& blocks_;
  int blockBits_;
  int blockSize_;
  const uint8_t* current_;
  int nextBuffer_;
  int nextRead_;
};

// ---------------------------------------------------------------------------
// Multi-block reverse reader (BytesStore has > 1 block)
// ---------------------------------------------------------------------------

class MultiBlockReverseReader final : public BytesReader {
 public:
  MultiBlockReverseReader(const std::vector<std::vector<uint8_t>>& blocks,
                          int blockBits, int blockSize)
      : blocks_(blocks),
        blockBits_(blockBits),
        blockSize_(blockSize),
        current_(blocks.empty() ? nullptr : blocks[0].data()),
        nextBuffer_(-1),
        nextRead_(0) {}

  uint8_t readByte() override {
    if (nextRead_ == -1) {
      current_ = blocks_[nextBuffer_--].data();
      nextRead_ = blockSize_ - 1;
    }
    return current_[nextRead_--];
  }

  void readBytes(uint8_t* dst, size_t len) override {
    for (size_t i = 0; i < len; ++i) {
      dst[i] = readByte();
    }
  }

  void skipBytes(size_t count) override {
    setPosition(getPosition() - static_cast<int64_t>(count));
  }

  int64_t getPosition() const override {
    return (static_cast<int64_t>(nextBuffer_) + 1) * blockSize_ + nextRead_;
  }

  void setPosition(int64_t pos) override {
    int bufferIndex = static_cast<int>(pos >> blockBits_);
    if (nextBuffer_ != bufferIndex - 1) {
      nextBuffer_ = bufferIndex - 1;
      current_ = blocks_[bufferIndex].data();
    }
    nextRead_ = static_cast<int>(pos & (blockSize_ - 1));
    assert(getPosition() == pos);
  }

  bool reversed() const override { return true; }

  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<MultiBlockReverseReader>(blocks_, blockBits_, blockSize_);
    c->nextBuffer_ = nextBuffer_;
    c->nextRead_ = nextRead_;
    c->current_ = current_;
    return c;
  }

 private:
  const std::vector<std::vector<uint8_t>>& blocks_;
  int blockBits_;
  int blockSize_;
  const uint8_t* current_;
  int nextBuffer_;
  int nextRead_;
};

// ---------------------------------------------------------------------------
// BytesStore
// ---------------------------------------------------------------------------

BytesStore::BytesStore(int blockBits)
    : blockBits_(blockBits),
      blockSize_(1 << blockBits),
      blockMask_(blockSize_ - 1),
      nextWrite_(blockSize_) {
  // nextWrite_ starts at blockSize_ to force new-block allocation on first write.
}

// Sequential append of one byte.
void BytesStore::writeByte(uint8_t b) {
  if (nextWrite_ == blockSize_) {
    blocks_.emplace_back(blockSize_);
    nextWrite_ = 0;
  }
  blocks_.back()[nextWrite_++] = b;
}

// Sequential append of len bytes.
void BytesStore::writeBytes(const uint8_t* src, size_t len) {
  while (len > 0) {
    int chunk = blockSize_ - nextWrite_;
    if (static_cast<int>(len) <= chunk) {
      std::memcpy(blocks_.back().data() + nextWrite_, src, len);
      nextWrite_ += static_cast<int>(len);
      break;
    } else {
      if (chunk > 0) {
        std::memcpy(blocks_.back().data() + nextWrite_, src, chunk);
        src += chunk;
        len -= chunk;
      }
      blocks_.emplace_back(blockSize_);
      nextWrite_ = 0;
    }
  }
}

// Absolute write of a single byte at dest.
void BytesStore::writeByte(int64_t dest, uint8_t b) {
  int blockIndex = static_cast<int>(dest >> blockBits_);
  blocks_[blockIndex][static_cast<int>(dest & blockMask_)] = b;
}

// Absolute write of len bytes at dest (backwards to handle overlapping copies).
// Uses memmove (not memcpy) because copyBytes() may pass a source pointer into
// the same block as dest, which is a valid overlapping copy in Java but UB with
// plain memcpy.
void BytesStore::writeBytes(int64_t dest, const uint8_t* b, size_t len) {
  assert(dest + static_cast<int64_t>(len) <= getPosition());

  int64_t end = dest + static_cast<int64_t>(len);
  int blockIndex = static_cast<int>(end >> blockBits_);
  int downTo = static_cast<int>(end & blockMask_);
  if (downTo == 0) {
    --blockIndex;
    downTo = blockSize_;
  }

  while (len > 0) {
    if (static_cast<int>(len) <= downTo) {
      std::memmove(blocks_[blockIndex].data() + (downTo - static_cast<int>(len)),
                   b, len);
      break;
    } else {
      len -= downTo;
      std::memmove(blocks_[blockIndex].data(), b + len,
                   static_cast<size_t>(downTo));
      --blockIndex;
      downTo = blockSize_;
    }
  }
}

// Write a big-endian int32 at absolute position.
void BytesStore::writeInt(int64_t pos, int32_t value) {
  int blockIndex = static_cast<int>(pos >> blockBits_);
  int upto = static_cast<int>(pos & blockMask_);
  int shift = 24;
  for (int i = 0; i < 4; ++i) {
    blocks_[blockIndex][upto++] = static_cast<uint8_t>(value >> shift);
    shift -= 8;
    if (upto == blockSize_) {
      upto = 0;
      ++blockIndex;
    }
  }
}

// Copy numBytes from DataInput.
void BytesStore::copyBytes(lucene::store::DataInput& input, int64_t numBytes) {
  assert(numBytes >= 0);
  int64_t len = numBytes;
  while (len > 0) {
    int chunk = blockSize_ - nextWrite_;
    int l = static_cast<int>(std::min(static_cast<int64_t>(chunk), len));
    if (l > 0) {
      input.readBytes(blocks_.back().data() + nextWrite_,
                      static_cast<size_t>(l));
      nextWrite_ += l;
      len -= l;
    } else {
      blocks_.emplace_back(blockSize_);
      nextWrite_ = 0;
    }
  }
}

// Absolute self-copy (backwards) from src to dest.
void BytesStore::copyBytes(int64_t src, int64_t dest, int len) {
  assert(src < dest);
  int64_t end = src + len;
  int blockIndex = static_cast<int>(end >> blockBits_);
  int downTo = static_cast<int>(end & blockMask_);
  if (downTo == 0) {
    --blockIndex;
    downTo = blockSize_;
  }
  const uint8_t* block = blocks_[blockIndex].data();

  while (len > 0) {
    if (len <= downTo) {
      writeBytes(dest, block + (downTo - len), static_cast<size_t>(len));
      break;
    } else {
      len -= downTo;
      writeBytes(dest + len, block, static_cast<size_t>(downTo));
      --blockIndex;
      block = blocks_[blockIndex].data();
      downTo = blockSize_;
    }
  }
}

// Copy to external byte array from absolute src position.
void BytesStore::copyBytes(int64_t src, uint8_t* dest, int offset, int len) const {
  int blockIndex = static_cast<int>(src >> blockBits_);
  int upto = static_cast<int>(src & blockMask_);
  while (len > 0) {
    int chunk = blockSize_ - upto;
    if (len <= chunk) {
      std::memcpy(dest + offset, blocks_[blockIndex].data() + upto,
                  static_cast<size_t>(len));
      break;
    } else {
      std::memcpy(dest + offset, blocks_[blockIndex].data() + upto,
                  static_cast<size_t>(chunk));
      ++blockIndex;
      upto = 0;
      len -= chunk;
      offset += chunk;
    }
  }
}

// Reverse bytes from srcPos to destPos inclusive.
void BytesStore::reverse(int64_t srcPos, int64_t destPos) {
  assert(srcPos < destPos);
  assert(destPos < getPosition());

  int srcBlockIndex = static_cast<int>(srcPos >> blockBits_);
  int src = static_cast<int>(srcPos & blockMask_);

  int destBlockIndex = static_cast<int>(destPos >> blockBits_);
  int dest = static_cast<int>(destPos & blockMask_);

  int limit = static_cast<int>(destPos - srcPos + 1) / 2;
  for (int i = 0; i < limit; ++i) {
    uint8_t b = blocks_[srcBlockIndex][src];
    blocks_[srcBlockIndex][src] = blocks_[destBlockIndex][dest];
    blocks_[destBlockIndex][dest] = b;

    ++src;
    if (src == blockSize_) {
      ++srcBlockIndex;
      src = 0;
    }
    --dest;
    if (dest == -1) {
      --destBlockIndex;
      dest = blockSize_ - 1;
    }
  }
}

// Advance write pointer by len (filling with uninitialized data).
void BytesStore::skipBytes(int len) {
  while (len > 0) {
    int chunk = blockSize_ - nextWrite_;
    if (len <= chunk) {
      nextWrite_ += len;
      break;
    } else {
      len -= chunk;
      blocks_.emplace_back(blockSize_);
      nextWrite_ = 0;
    }
  }
}

int64_t BytesStore::getPosition() const {
  return (static_cast<int64_t>(blocks_.size()) - 1) * blockSize_ + nextWrite_;
}

void BytesStore::truncate(int64_t newLen) {
  assert(newLen <= getPosition());
  assert(newLen >= 0);
  int blockIndex = static_cast<int>(newLen >> blockBits_);
  nextWrite_ = static_cast<int>(newLen & blockMask_);
  if (nextWrite_ == 0) {
    --blockIndex;
    nextWrite_ = blockSize_;
  }
  blocks_.resize(static_cast<size_t>(blockIndex + 1));
  assert(newLen == getPosition());
}

void BytesStore::finish() {
  if (!blocks_.empty() && nextWrite_ < blockSize_) {
    // Trim the last block to the bytes actually written.
    blocks_.back().resize(static_cast<size_t>(nextWrite_));
  }
}

void BytesStore::writeTo(lucene::store::DataOutput& out) {
  for (auto& block : blocks_) {
    out.writeBytes(block.data(), block.size());
  }
}

std::unique_ptr<BytesReader> BytesStore::getForwardReader() {
  if (blocks_.size() == 1) {
    return std::make_unique<ForwardBytesReader>(blocks_[0]);
  }
  return std::make_unique<MultiBlockForwardReader>(blocks_, blockBits_, blockSize_);
}

std::unique_ptr<BytesReader> BytesStore::getReverseReader() {
  return getReverseReader(true);
}

std::unique_ptr<BytesReader> BytesStore::getReverseReader(bool allowSingle) {
  if (allowSingle && blocks_.size() == 1) {
    return std::make_unique<ReverseBytesReader>(blocks_[0]);
  }
  return std::make_unique<MultiBlockReverseReader>(blocks_, blockBits_, blockSize_);
}

std::string BytesStore::toString() const {
  std::ostringstream ss;
  ss << "BytesStore(numBlocks=" << blocks_.size() << ")";
  return ss.str();
}

}  // namespace lucene::util::fst
