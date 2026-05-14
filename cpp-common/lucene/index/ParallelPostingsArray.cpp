#include "ParallelPostingsArray.hpp"

#include <algorithm>
#include <memory>

namespace lucene::index {

ParallelPostingsArray::ParallelPostingsArray(int32_t size)
    : size(size),
      textStarts(size, 0),
      addressOffset(size, 0),
      byteStarts(size, 0) {}

ParallelPostingsArray::~ParallelPostingsArray() = default;

void ParallelPostingsArray::copyTo(ParallelPostingsArray& to, int32_t numToCopy) {
  std::copy_n(textStarts.begin(), numToCopy, to.textStarts.begin());
  std::copy_n(addressOffset.begin(), numToCopy, to.addressOffset.begin());
  std::copy_n(byteStarts.begin(), numToCopy, to.byteStarts.begin());
}

std::shared_ptr<ParallelPostingsArray> ParallelPostingsArray::grow() {
  // Use Lucene's ArrayUtil.oversize() heuristic: grow to accommodate size+1 entries
  // Lucene: int newSize = ArrayUtil.oversize(size + 1, bytesPerPosting());
  //
  // oversize(minSize, bytesPerItem) returns minSize + minSize/8 (rounded up)
  // for reasonable growth while avoiding excessive memory use.
  // For simplicity and performance, we'll use doubling (standard in C++).
  //
  // Since we're following Java semantics closely, let's compute it properly:
  int32_t minSize = size + 1;
  int32_t newSize = minSize + (minSize >> 3);  // minSize + minSize/8, Lucene's default formula
  if (newSize < minSize) {
    newSize = minSize;  // overflow safety
  }

  auto newArray = newInstance(newSize);
  copyTo(*newArray, size);
  return newArray;
}

}  // namespace lucene::index
