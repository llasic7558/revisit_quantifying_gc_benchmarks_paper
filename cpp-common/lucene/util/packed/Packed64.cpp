#include "Packed64.hpp"

#include <algorithm>

namespace lucene::util::packed {

Packed64::Packed64(int valueCount, int bitsPerValue)
    : valueCount_(valueCount), bitsPerValue_(bitsPerValue),
      maskRight_(bitsPerValue == 64 ? ~0ULL : (1ULL << bitsPerValue) - 1),
      bpvMinusBlockSize_(bitsPerValue - 64) {
  int64_t totalBits = static_cast<int64_t>(valueCount) * bitsPerValue;
  int64_t numBlocks = (totalBits + 63) / 64;
  blocks_.assign(static_cast<size_t>(numBlocks), 0);
}

int64_t Packed64::get(int index) const {
  int64_t majorBitPos = static_cast<int64_t>(index) * bitsPerValue_;
  int64_t elementPos = majorBitPos >> 6;
  int endBits = static_cast<int>(majorBitPos & 63) + bpvMinusBlockSize_;
  if (endBits <= 0) {
    return static_cast<int64_t>((blocks_[elementPos] >> -endBits) & maskRight_);
  }
  return static_cast<int64_t>(
      ((blocks_[elementPos] << endBits) |
       (blocks_[elementPos + 1] >> (64 - endBits))) &
      maskRight_);
}

void Packed64::set(int index, int64_t value) {
  uint64_t uv = static_cast<uint64_t>(value) & maskRight_;
  int64_t majorBitPos = static_cast<int64_t>(index) * bitsPerValue_;
  int64_t elementPos = majorBitPos >> 6;
  int endBits = static_cast<int>(majorBitPos & 63) + bpvMinusBlockSize_;
  if (endBits <= 0) {
    blocks_[elementPos] =
        (blocks_[elementPos] & ~(maskRight_ << -endBits)) | (uv << -endBits);
    return;
  }
  blocks_[elementPos] =
      (blocks_[elementPos] & ~(maskRight_ >> endBits)) | (uv >> endBits);
  blocks_[elementPos + 1] =
      (blocks_[elementPos + 1] & (~0ULL >> endBits)) | (uv << (64 - endBits));
}

void Packed64::clear() { std::fill(blocks_.begin(), blocks_.end(), 0); }

}  // namespace lucene::util::packed
