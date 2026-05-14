#include "IntBlockPool.hpp"

#include <cstring>
#include <memory>
#include <utility>

namespace lucene::util {

IntBlockPool::IntBlockPool(std::shared_ptr<Allocator> allocator)
    : allocator_(std::move(allocator)) {}

void IntBlockPool::nextBuffer() {
  buffers.push_back(allocator_->getIntBlock());
  bufferUpto_++;
  buffer = buffers[bufferUpto_].data();
  intUpto = 0;
  intOffset += INT_BLOCK_SIZE;
}

void IntBlockPool::append(int32_t v) {
  if (intUpto >= INT_BLOCK_SIZE) nextBuffer();
  buffer[intUpto++] = v;
}

int32_t IntBlockPool::read(size_t pos) const {
  size_t buf = pos >> INT_BLOCK_SHIFT;
  size_t off = pos & INT_BLOCK_MASK;
  return buffers[buf][off];
}

void IntBlockPool::reset(bool zeroFillBuffers, bool reuseFirst) {
  if (bufferUpto_ != -1) {
    if (zeroFillBuffers) {
      for (int i = 0; i <= bufferUpto_; i++) {
        std::memset(buffers[i].data(), 0, INT_BLOCK_SIZE * sizeof(int32_t));
      }
    }
    if (reuseFirst && !buffers.empty()) {
      // Keep the first buffer; drop everything else.
      buffers.resize(1);
      bufferUpto_ = 0;
      buffer = buffers[0].data();
      intUpto = 0;
      intOffset = 0;
    } else {
      buffers.clear();
      bufferUpto_ = -1;
      buffer = nullptr;
      intUpto = INT_BLOCK_SIZE;
      intOffset = static_cast<int64_t>(-INT_BLOCK_SIZE);
    }
  }
}

}  // namespace lucene::util
