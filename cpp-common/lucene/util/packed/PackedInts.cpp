#include "PackedInts.hpp"

#include <memory>

#include "Packed64.hpp"

namespace lucene::util::packed {

std::shared_ptr<PackedInts::Mutable> PackedInts::getMutable(int valueCount,
                                                             int bitsPerValue) {
  return std::make_shared<Packed64>(valueCount, bitsPerValue);
}

int PackedInts::bitsRequired(int64_t maxValue) {
  if (maxValue < 0) return 64;
  int bits = 0;
  while (maxValue > 0) {
    bits++;
    maxValue >>= 1;
  }
  return bits;
}

int64_t PackedInts::maxValue(int bitsPerValue) {
  return bitsPerValue == 64 ? -1LL : (1LL << bitsPerValue) - 1LL;
}

}  // namespace lucene::util::packed
