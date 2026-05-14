#pragma once

#include <cstdint>
#include <vector>

#include "../../store/DataOutput.hpp"

namespace lucene::util::packed {

class MonotonicBlockPackedWriter {
 public:
  MonotonicBlockPackedWriter(lucene::store::DataOutput* out, int blockSize);
  void add(int64_t v);
  void finish();

 private:
  lucene::store::DataOutput* out_;
  const int blockSize_;
  std::vector<int64_t> values_;
  int64_t totalCount_ = 0;

  void flush();
};

}  // namespace lucene::util::packed
