#pragma once

#include <cstdint>
#include <vector>

#include "PackedInts.hpp"

namespace lucene::util::packed {

class Packed64 : public PackedInts::Mutable {
 public:
  Packed64(int valueCount, int bitsPerValue);

  int64_t get(int index) const override;
  void set(int index, int64_t value) override;
  int size() const override { return valueCount_; }
  int getBitsPerValue() const override { return bitsPerValue_; }
  void clear() override;

 private:
  std::vector<uint64_t> blocks_;
  int valueCount_;
  int bitsPerValue_;
  uint64_t maskRight_;
  int bpvMinusBlockSize_;
};

}  // namespace lucene::util::packed
