#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace lucene::util {

class ArrayUtil {
 public:
  static int oversize(int minTargetSize, int bytesPerElement);

  template <class T>
  static std::vector<T> grow(const std::vector<T>& v, int minSize) {
    if (static_cast<int>(v.size()) >= minSize) return v;
    std::vector<T> out(static_cast<size_t>(oversize(minSize, static_cast<int>(sizeof(T)))));
    std::copy(v.begin(), v.end(), out.begin());
    return out;
  }

  template <class T>
  static std::vector<T>& grow_inplace(std::vector<T>& v, int minSize) {
    if (static_cast<int>(v.size()) < minSize) {
      v.resize(static_cast<size_t>(oversize(minSize, static_cast<int>(sizeof(T)))));
    }
    return v;
  }
};

}  // namespace lucene::util
