#include "util/ByteBlockPool.hpp"

#include <cassert>
#include <cstdio>
#include <memory>

using namespace lucene::util;

static void test_single_byte_appends() {
  auto allocator = std::make_shared<ByteBlockPool::DirectAllocator>();
  ByteBlockPool pool(allocator);
  pool.nextBuffer();

  for (int i = 0; i < 100; i++) pool.append(static_cast<uint8_t>(i));

  for (int i = 0; i < 100; i++) {
    uint8_t got = pool.read(i);
    assert(got == static_cast<uint8_t>(i));
  }
}

static void test_spans_blocks() {
  auto allocator = std::make_shared<ByteBlockPool::DirectAllocator>();
  ByteBlockPool pool(allocator);
  pool.nextBuffer();

  const int N = 40000;
  for (int i = 0; i < N; i++) pool.append(static_cast<uint8_t>(i & 0xFF));
  for (int i = 0; i < N; i++) {
    uint8_t got = pool.read(i);
    assert(got == static_cast<uint8_t>(i & 0xFF));
  }
}

int main() {
  test_single_byte_appends();
  test_spans_blocks();
  std::printf("test_byte_block_pool_main: all 2 tests passed\n");
  return 0;
}
