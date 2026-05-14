#include "util/packed/PackedInts.hpp"
#include "util/packed/Packed64.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <random>

using namespace lucene::util::packed;

static void test_roundtrip_at_width(int bitsPerValue) {
  const int N = 500;
  Packed64 m(N, bitsPerValue);
  int64_t mask = bitsPerValue >= 64 ? -1LL : (1LL << bitsPerValue) - 1LL;
  std::mt19937_64 rng(static_cast<uint64_t>(bitsPerValue));
  for (int i = 0; i < N; i++) {
    int64_t v = static_cast<int64_t>(rng() & static_cast<uint64_t>(mask));
    m.set(i, v);
    assert(m.get(i) == v);
  }
  rng.seed(static_cast<uint64_t>(bitsPerValue));
  for (int i = 0; i < N; i++) {
    int64_t v = static_cast<int64_t>(rng() & static_cast<uint64_t>(mask));
    assert(m.get(i) == v);
  }
}

static void test_all_widths() {
  for (int bpv = 1; bpv <= 64; bpv++) test_roundtrip_at_width(bpv);
}

static void test_width_boundaries() {
  Packed64 m(5, 7);
  m.set(0, 0); m.set(1, 1); m.set(2, 63); m.set(3, 64); m.set(4, 127);
  assert(m.get(0) == 0);
  assert(m.get(1) == 1);
  assert(m.get(2) == 63);
  assert(m.get(3) == 64);
  assert(m.get(4) == 127);
}

int main() {
  test_all_widths();
  test_width_boundaries();
  std::printf("test_packed_ints_main: all widths 1..64 passed\n");
  return 0;
}
