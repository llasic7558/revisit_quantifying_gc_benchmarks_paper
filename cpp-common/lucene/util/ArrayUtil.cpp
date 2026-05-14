#include "ArrayUtil.hpp"

namespace lucene::util {

int ArrayUtil::oversize(int minTargetSize, int bytesPerElement) {
  if (minTargetSize < 0) return 0;
  if (minTargetSize == 0) return 0;

  int extra = minTargetSize >> 3;
  if (extra < 3) extra = 3;
  int newSize = minTargetSize + extra;

  if (bytesPerElement == 1) return (newSize + 7) & ~7;
  if (bytesPerElement == 2) return (newSize + 3) & ~3;
  if (bytesPerElement == 4) return (newSize + 1) & ~1;
  return newSize;
}

}  // namespace lucene::util
