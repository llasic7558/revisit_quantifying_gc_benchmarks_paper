#include "util/IntBlockPool.hpp"

#include <cassert>
#include <cstdio>
#include <memory>

using namespace lucene::util;

static void test_basic_appends() {
  auto alloc = std::make_shared<IntBlockPool::DirectAllocator>();
  IntBlockPool pool(alloc);
  pool.nextBuffer();
  for (int i = 0; i < 100; i++) pool.append(i * 7);
  for (int i = 0; i < 100; i++) assert(pool.read(i) == i * 7);
}

static void test_spans_blocks() {
  auto alloc = std::make_shared<IntBlockPool::DirectAllocator>();
  IntBlockPool pool(alloc);
  pool.nextBuffer();
  const int N = 10000;
  for (int i = 0; i < N; i++) pool.append(i);
  for (int i = 0; i < N; i++) assert(pool.read(i) == i);
}

int main() {
  test_basic_appends();
  test_spans_blocks();
  std::printf("test_int_block_pool_main: all 2 tests passed\n");
  return 0;
}
