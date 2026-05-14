// Phase 2 Task 12 — PForUtil round-trip + prefixSum32 tests

#include "codecs/lucene90/PForUtil.hpp"
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace lucene::codecs::lucene90;
using namespace lucene::store;

// ---------------------------------------------------------------------------
// Minimal in-memory DataOutput / DataInput helpers (same pattern as ForUtil test)
// ---------------------------------------------------------------------------

namespace {

class MemOut : public DataOutput {
 public:
  std::vector<uint8_t> bytes;
  void writeByte(uint8_t b) override { bytes.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    bytes.insert(bytes.end(), src, src + len);
  }
};

class MemIn : public DataInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos = 0;
  explicit MemIn(const std::vector<uint8_t>& s) : src(s) {}
  uint8_t readByte() override { return src[pos++]; }
  void readBytes(uint8_t* dst, size_t len) override {
    std::memcpy(dst, src.data() + pos, len);
    pos += len;
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<MemIn>(src);
    c->pos = pos;
    return c;
  }
};

}  // namespace

// ---------------------------------------------------------------------------
// Test 1: No-exception case — all values small (0..127, fit in 7 bits)
// ---------------------------------------------------------------------------
static void test_no_exceptions() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = i;  // 0..127

  // Save a copy because encode() mutates longs in-place (masks out exceptions)
  int64_t saved[N];
  std::memcpy(saved, input, sizeof(input));

  MemOut out;
  pfu.encode(input, out);

  MemIn in(out.bytes);
  int64_t decoded[N];
  pfu.decode(in, decoded);

  for (int i = 0; i < N; ++i) {
    if (decoded[i] != saved[i]) {
      std::printf("FAIL test_no_exceptions idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(saved[i]),
                  static_cast<long long>(decoded[i]));
      assert(false && "no-exception round-trip mismatch");
    }
  }
  std::printf("  PASS test_no_exceptions\n");
}

// ---------------------------------------------------------------------------
// Test 2: Exception case — most values small, a few large outliers.
//   position 50  = 1,000,000  (requires ~20 bits)
//   position 100 = 50,000,000 (requires ~26 bits)
// ---------------------------------------------------------------------------
static void test_with_exceptions() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = i;  // baseline 0..127
  input[50]  = 1000000L;
  input[100] = 50000000L;

  int64_t saved[N];
  std::memcpy(saved, input, sizeof(input));

  MemOut out;
  pfu.encode(input, out);

  MemIn in(out.bytes);
  int64_t decoded[N];
  pfu.decode(in, decoded);

  for (int i = 0; i < N; ++i) {
    if (decoded[i] != saved[i]) {
      std::printf("FAIL test_with_exceptions idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(saved[i]),
                  static_cast<long long>(decoded[i]));
      assert(false && "exception round-trip mismatch");
    }
  }
  std::printf("  PASS test_with_exceptions (outliers at pos 50, 100)\n");
}

// ---------------------------------------------------------------------------
// Test 3: Maximum exceptions — 7 outliers scattered across the block.
// ---------------------------------------------------------------------------
static void test_max_exceptions() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = i % 16;  // 0..15, fit in 4 bits

  // Place 7 large outliers
  const int positions[7] = {5, 20, 40, 60, 80, 100, 120};
  const int64_t outliers[7] = {
    100000L, 200000L, 300000L, 400000L, 500000L, 600000L, 700000L
  };
  for (int k = 0; k < 7; ++k) {
    input[positions[k]] = outliers[k];
  }

  int64_t saved[N];
  std::memcpy(saved, input, sizeof(input));

  MemOut out;
  pfu.encode(input, out);

  MemIn in(out.bytes);
  int64_t decoded[N];
  pfu.decode(in, decoded);

  for (int i = 0; i < N; ++i) {
    if (decoded[i] != saved[i]) {
      std::printf("FAIL test_max_exceptions idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(saved[i]),
                  static_cast<long long>(decoded[i]));
      assert(false && "max-exceptions round-trip mismatch");
    }
  }
  std::printf("  PASS test_max_exceptions (7 outliers)\n");
}

// ---------------------------------------------------------------------------
// Test 4: All-equal case (bpv=0 path) — encode uses VLong
// ---------------------------------------------------------------------------
static void test_all_equal() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = 42;

  int64_t saved[N];
  std::memcpy(saved, input, sizeof(input));

  MemOut out;
  pfu.encode(input, out);

  MemIn in(out.bytes);
  int64_t decoded[N];
  pfu.decode(in, decoded);

  for (int i = 0; i < N; ++i) {
    if (decoded[i] != saved[i]) {
      std::printf("FAIL test_all_equal idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(saved[i]),
                  static_cast<long long>(decoded[i]));
      assert(false && "all-equal mismatch");
    }
  }
  std::printf("  PASS test_all_equal (bpv=0 path, value=42)\n");
}

// ---------------------------------------------------------------------------
// Test 5: skip() — encode two blocks, skip the first, decode the second.
// ---------------------------------------------------------------------------
static void test_skip() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  // Block A (skip this one)
  int64_t blockA[N];
  for (int i = 0; i < N; ++i) blockA[i] = i;
  blockA[50] = 999999L;  // one exception

  // Block B (decode this one)
  int64_t blockB[N];
  for (int i = 0; i < N; ++i) blockB[i] = i + 1000;
  int64_t savedB[N];
  std::memcpy(savedB, blockB, sizeof(blockB));

  MemOut out;
  pfu.encode(blockA, out);
  pfu.encode(blockB, out);

  MemIn in(out.bytes);
  pfu.skip(in);  // skip block A

  int64_t decoded[N];
  pfu.decode(in, decoded);

  for (int i = 0; i < N; ++i) {
    if (decoded[i] != savedB[i]) {
      std::printf("FAIL test_skip idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(savedB[i]),
                  static_cast<long long>(decoded[i]));
      assert(false && "skip+decode mismatch");
    }
  }
  std::printf("  PASS test_skip\n");
}

// ---------------------------------------------------------------------------
// Test 6: prefixSum32 with a known delta pattern.
//
// Setup: packed 64 longs, each holding two 32-bit delta values.
// We use all-ones deltas (delta=1 for both high and low lanes) with base=0.
// After prefixSum32, values should be 1..128 (the identity+1 sequence).
//
// For all-ones deltas packed two-per-long:
//   longs[i] = (1L << 32) | 1L  for i in 0..63
//   base = 0
//
// After innerPrefixSum32: longs[i] = (i+1)*((1L<<32)|1L) in high/low
// After expand32:
//   longs[i]    = i+1           for i in 0..63
//   longs[64+i] = i+1           for i in 0..63 (before correction)
// Then add longs[63]=64 to longs[64..127]:
//   longs[64+i] = (i+1)+64 = i+65  for i in 0..63
//
// So longs[0..127] = 1,2,...,64, 65,66,...,128. Correct.
// ---------------------------------------------------------------------------
static void test_prefix_sum32() {
  const int HALF = ForUtil::BLOCK_SIZE / 2;  // 64
  const int N    = ForUtil::BLOCK_SIZE;      // 128

  int64_t longs[N];
  // Pack delta=1 into both 32-bit halves of each of the first 64 longs.
  // longs[64..127] are unused (expand32 will overwrite them).
  const int64_t packed1 = (INT64_C(1) << 32) | INT64_C(1);
  for (int i = 0; i < HALF; ++i) longs[i] = packed1;
  // longs[64..127] will be filled by expand32, initialize to 0
  for (int i = HALF; i < N; ++i) longs[i] = 0;

  PForUtil::prefixSum32(longs, 0);

  // After prefix sum with base=0 and all deltas=1: longs should be 1..128
  for (int i = 0; i < N; ++i) {
    if (longs[i] != static_cast<int64_t>(i + 1)) {
      std::printf("FAIL test_prefix_sum32 idx=%d expected=%d got=%lld\n",
                  i, i + 1, static_cast<long long>(longs[i]));
      assert(false && "prefixSum32 mismatch");
    }
  }
  std::printf("  PASS test_prefix_sum32 (all-ones deltas, base=0)\n");
}

// ---------------------------------------------------------------------------
// Test 7: prefixSum32 with a non-zero base.
// Same setup as test_prefix_sum32 but base=1000.
// Expected: longs[i] = 1000 + (i+1) = 1001, 1002, ..., 1128
// ---------------------------------------------------------------------------
static void test_prefix_sum32_with_base() {
  const int HALF = ForUtil::BLOCK_SIZE / 2;
  const int N    = ForUtil::BLOCK_SIZE;

  int64_t longs[N];
  const int64_t packed1 = (INT64_C(1) << 32) | INT64_C(1);
  for (int i = 0; i < HALF; ++i) longs[i] = packed1;
  for (int i = HALF; i < N; ++i) longs[i] = 0;

  const int64_t base = 1000;
  PForUtil::prefixSum32(longs, base);

  for (int i = 0; i < N; ++i) {
    const int64_t expected = base + static_cast<int64_t>(i + 1);
    if (longs[i] != expected) {
      std::printf("FAIL test_prefix_sum32_with_base idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(expected),
                  static_cast<long long>(longs[i]));
      assert(false && "prefixSum32 with base mismatch");
    }
  }
  std::printf("  PASS test_prefix_sum32_with_base (base=1000)\n");
}

// ---------------------------------------------------------------------------
// Test 8: decodeAndPrefixSum — encode deltas, decode + prefix sum, verify.
// Use deltas = 1 (all ones) with base = 100.
// Expected result: 101, 102, ..., 228.
// ---------------------------------------------------------------------------
static void test_decode_and_prefix_sum() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  // All deltas = 1
  int64_t deltas[N];
  for (int i = 0; i < N; ++i) deltas[i] = 1;

  MemOut out;
  pfu.encode(deltas, out);

  MemIn in(out.bytes);
  int64_t result[N];
  pfu.decodeAndPrefixSum(in, 100, result);

  for (int i = 0; i < N; ++i) {
    const int64_t expected = 100 + static_cast<int64_t>(i + 1);
    if (result[i] != expected) {
      std::printf("FAIL test_decode_and_prefix_sum idx=%d expected=%lld got=%lld\n",
                  i, static_cast<long long>(expected),
                  static_cast<long long>(result[i]));
      assert(false && "decodeAndPrefixSum mismatch");
    }
  }
  std::printf("  PASS test_decode_and_prefix_sum (delta=1, base=100)\n");
}

// ---------------------------------------------------------------------------
// Test 9: decodeAndPrefixSum — constant delta > 1, no exceptions
// ---------------------------------------------------------------------------
static void test_decode_and_prefix_sum_const_delta() {
  ForUtil fu;
  PForUtil pfu(fu);
  const int N = ForUtil::BLOCK_SIZE;

  const int64_t delta = 5;
  int64_t deltas[N];
  for (int i = 0; i < N; ++i) deltas[i] = delta;

  MemOut out;
  pfu.encode(deltas, out);

  MemIn in(out.bytes);
  int64_t result[N];
  const int64_t base = 0;
  pfu.decodeAndPrefixSum(in, base, result);

  for (int i = 0; i < N; ++i) {
    const int64_t expected = static_cast<int64_t>(i + 1) * delta + base;
    if (result[i] != expected) {
      std::printf("FAIL test_decode_and_prefix_sum_const_delta idx=%d "
                  "expected=%lld got=%lld\n",
                  i, static_cast<long long>(expected),
                  static_cast<long long>(result[i]));
      assert(false && "decodeAndPrefixSum const-delta mismatch");
    }
  }
  std::printf("  PASS test_decode_and_prefix_sum_const_delta (delta=5, base=0)\n");
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main() {
  std::printf("test_pfor_util_main: running PForUtil tests\n");

  test_no_exceptions();
  test_with_exceptions();
  test_max_exceptions();
  test_all_equal();
  test_skip();
  test_prefix_sum32();
  test_prefix_sum32_with_base();
  test_decode_and_prefix_sum();
  test_decode_and_prefix_sum_const_delta();

  std::printf("test_pfor_util_main: all tests passed\n");
  return 0;
}
