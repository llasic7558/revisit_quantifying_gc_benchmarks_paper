#pragma once

#include <cstdint>

namespace lucene::store {

struct FlushInfo {
  const int32_t numDocs;
  const int64_t estimatedSegmentSize;
  FlushInfo(int32_t n, int64_t sz) : numDocs(n), estimatedSegmentSize(sz) {}
};

}  // namespace lucene::store
