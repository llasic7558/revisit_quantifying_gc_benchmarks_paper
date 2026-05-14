#pragma once

#include <cstdint>
#include <vector>

#include "../../store/DataInput.hpp"

namespace lucene::util::packed {

class MonotonicBlockPackedReader {
 public:
  MonotonicBlockPackedReader(lucene::store::DataInput* in, int blockSize,
                             int64_t valueCount);
  int64_t get(int64_t index) const;
  int64_t size() const { return valueCount_; }

 private:
  struct Block {
    int64_t min;
    float avg;
    std::vector<int64_t> values;  // residuals (may be all-zero if bpv==0)
  };
  std::vector<Block> blocks_;
  int blockSize_;
  int64_t valueCount_;
};

}  // namespace lucene::util::packed
