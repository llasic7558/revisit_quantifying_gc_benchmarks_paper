// Phase fair-perf T4 — BytesArena slice semantics.
//
// Asserts:
//  - allocate copies bytes; data() returns logical first byte
//  - independent allocations have stable independent backing
//  - concat returns a single slice covering both inputs
//  - owned-mode BytesRef still works via the same data() accessor
//  - arena slice and owned BytesRef compare equal by value
//  - block-rollover (allocations crossing kBlockSize) keeps prior slices valid
#include "BytesRef.hpp"
#include "util/BytesArena.hpp"
#include <cassert>
#include <cstring>

int main() {
  using namespace lucene;
  BytesArena a;

  uint8_t hello[5] = {'h','e','l','l','o'};
  BytesRef r = a.allocate(hello, 5);
  assert(r.length == 5);
  assert(std::memcmp(r.data(), "hello", 5) == 0);

  BytesRef r2 = a.allocate(hello, 5);
  assert(r == r2);             // value-equal
  assert(r.data() != r2.data()); // independent backing

  BytesRef cat = a.concat(r, r2);
  assert(cat.length == 10);
  assert(std::memcmp(cat.data(), "hellohello", 10) == 0);

  BytesRef owned(std::vector<uint8_t>{'w','o','r','l','d'});
  assert(owned.length == 5);
  assert(std::memcmp(owned.data(), "world", 5) == 0);

  uint8_t world_buf[5] = {'w','o','r','l','d'};
  BytesRef arena_world = a.allocate(world_buf, 5);
  assert(arena_world == owned);

  // Block-rollover: keep a slice from block 0, force allocation into block 1
  // by spending most of block 0, then verify the original slice is still readable.
  BytesRef pinned = a.allocate(hello, 5);  // anchor in block 0 (or wherever)
  uint8_t filler[1024];
  for (int i = 0; i < 1024; ++i) filler[i] = static_cast<uint8_t>(i & 0xFF);
  // BytesArena.kBlockSize is 64KB; 80 * 1KB = 80KB > one block
  for (int i = 0; i < 80; ++i) (void)a.allocate(filler, sizeof(filler));
  // Pinned slice must still read correctly.
  assert(pinned.length == 5);
  assert(std::memcmp(pinned.data(), "hello", 5) == 0);

  return 0;
}
