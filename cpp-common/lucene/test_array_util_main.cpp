#include "util/ArrayUtil.hpp"
#include <cassert>
#include <cstdio>

using namespace lucene::util;

static void test_oversize_growth() {
  assert(ArrayUtil::oversize(0, 4) == 0);
  assert(ArrayUtil::oversize(1, 4) >= 1);
  assert(ArrayUtil::oversize(100, 4) >= 100);
  int prev = 0;
  for (int i = 0; i < 1000; i++) {
    int n = ArrayUtil::oversize(i, 4);
    assert(n >= i);
    assert(n >= prev);
    prev = n;
  }
}

static void test_grow_byte_array() {
  std::vector<uint8_t> v{1, 2, 3};
  auto bigger = ArrayUtil::grow(v, 10);
  assert(bigger.size() >= 10);
  assert(bigger[0] == 1 && bigger[1] == 2 && bigger[2] == 3);
}

static void test_grow_int_array() {
  std::vector<int32_t> v{10, 20, 30};
  auto bigger = ArrayUtil::grow(v, 8);
  assert(bigger.size() >= 8);
  assert(bigger[0] == 10 && bigger[1] == 20 && bigger[2] == 30);
}

int main() {
  test_oversize_growth();
  test_grow_byte_array();
  test_grow_int_array();
  std::printf("test_array_util_main: all 3 tests passed\n");
  return 0;
}
