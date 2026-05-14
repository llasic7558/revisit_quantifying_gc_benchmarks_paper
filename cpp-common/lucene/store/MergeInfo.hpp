#pragma once

#include <cstdint>

namespace lucene::store {

struct MergeInfo {
  const int32_t totalMaxDoc;
  const int64_t estimatedMergeBytes;
  const bool isExternal;
  const int32_t mergeMaxNumSegments;

  MergeInfo(int32_t d, int64_t sz, bool ext, int32_t maxSegs)
      : totalMaxDoc(d), estimatedMergeBytes(sz), isExternal(ext),
        mergeMaxNumSegments(maxSegs) {}
};

}  // namespace lucene::store
