#pragma once

#include <cstdint>
#include <vector>

#include "../../store/DataOutput.hpp"

namespace lucene::util::packed {

class DirectWriter {
 public:
  DirectWriter(lucene::store::DataOutput* out, int64_t numValues, int bitsPerValue);

  void add(int64_t v);
  void finish();

  static int bitsRequired(int64_t maxValue);
  static int roundBits(int bitsRequired);

 private:
  lucene::store::DataOutput* out_;
  int64_t numValues_;
  int bitsPerValue_;
  int64_t count_ = 0;
  uint64_t pending_ = 0;
  int pendingBits_ = 0;
  bool finished_ = false;
};

}  // namespace lucene::util::packed
