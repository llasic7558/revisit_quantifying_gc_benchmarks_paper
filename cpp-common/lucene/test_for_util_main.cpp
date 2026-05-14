// Phase 2 Task 11 — ForUtil round-trip tests
// TODO(Phase 2 Task 24): add full bpv coverage via binary fixture files.

#include "codecs/lucene90/ForUtil.hpp"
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
// Minimal in-memory DataOutput / DataInput helpers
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
// Test helpers
// ---------------------------------------------------------------------------

static void check_roundtrip(int bpv, const char* label) {
  const int N = ForUtil::BLOCK_SIZE;
  const int64_t maxVal = (INT64_C(1) << bpv) - 1;

  // Build known input: values cycling 0..maxVal
  int64_t input[N];
  for (int i = 0; i < N; ++i) {
    input[i] = static_cast<int64_t>(i) % (maxVal + 1);
  }

  ForUtil fu;
  MemOut out;
  fu.encode(input, bpv, out);

  // Verify byte count matches numBytes()
  int expected_bytes = fu.numBytes(bpv);
  assert(static_cast<int>(out.bytes.size()) == expected_bytes &&
         "encode produced wrong number of bytes");

  // Decode and compare
  MemIn in(out.bytes);
  int64_t decoded[N];
  fu.decode(bpv, in, decoded);

  for (int i = 0; i < N; ++i) {
    if (decoded[i] != input[i]) {
      std::printf("FAIL %s bpv=%d idx=%d: expected=%lld got=%lld\n",
                  label, bpv, i,
                  static_cast<long long>(input[i]),
                  static_cast<long long>(decoded[i]));
      assert(false && "decode mismatch");
    }
  }
  std::printf("  PASS bpv=%d (%s)\n", bpv, label);
}

// ---------------------------------------------------------------------------
// Test: bpv=1 — hand-verify expand8 output
// bpv=1 packs 128 bits (128 1-bit values) into 16 bytes.
// Values: alternating 0, 1, 0, 1, ...
// After encode+decode all values should be 0 or 1.
// ---------------------------------------------------------------------------
static void test_bpv1() {
  ForUtil fu;
  const int N = ForUtil::BLOCK_SIZE;

  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = i & 1;

  MemOut out;
  fu.encode(input, 1, out);
  assert(static_cast<int>(out.bytes.size()) == fu.numBytes(1));

  MemIn in(out.bytes);
  int64_t decoded[N];
  fu.decode(1, in, decoded);

  for (int i = 0; i < N; ++i) {
    assert(decoded[i] == input[i] && "bpv=1 mismatch");
  }
  std::printf("  PASS bpv=1 (alternating 0/1)\n");
}

// ---------------------------------------------------------------------------
// Test: bpv=8 — 128 bytes, each byte is one value (trivial)
// Values 0..127 fit in 7 bits but we test at bpv=8 for simplicity.
// ---------------------------------------------------------------------------
static void test_bpv8() {
  ForUtil fu;
  const int N = ForUtil::BLOCK_SIZE;

  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = i;  // 0..127, all < 256

  MemOut out;
  fu.encode(input, 8, out);
  // numBytes(8) = 8 << (7-3) = 8 << 4 = 128
  assert(static_cast<int>(out.bytes.size()) == 128);

  MemIn in(out.bytes);
  int64_t decoded[N];
  fu.decode(8, in, decoded);

  for (int i = 0; i < N; ++i) {
    assert(decoded[i] == input[i] && "bpv=8 mismatch");
  }
  std::printf("  PASS bpv=8 (0..127)\n");
}

// ---------------------------------------------------------------------------
// Test: bpv=25..31 — triggers decodeSlow path (bpv > 24, bpv < 32)
// bpv=32 is not valid: MASKS32 only has 32 entries (indices 0..31).
// ---------------------------------------------------------------------------
static void test_bpv_slow() {
  ForUtil fu;
  const int N = ForUtil::BLOCK_SIZE;

  // Test bpv=25 (first "slow" case after the specialized 24)
  for (int bpv = 25; bpv <= 31; ++bpv) {
    const int64_t maxVal = (INT64_C(1) << bpv) - 1;
    int64_t input[N];
    for (int i = 0; i < N; ++i) input[i] = static_cast<int64_t>(i) % (maxVal + 1);

    MemOut out;
    fu.encode(input, bpv, out);
    assert(static_cast<int>(out.bytes.size()) == fu.numBytes(bpv));

    MemIn in(out.bytes);
    int64_t decoded[N];
    fu.decode(bpv, in, decoded);

    for (int i = 0; i < N; ++i) {
      if (decoded[i] != input[i]) {
        std::printf("FAIL bpv=%d idx=%d expected=%lld got=%lld\n",
                    bpv, i, static_cast<long long>(input[i]),
                    static_cast<long long>(decoded[i]));
        assert(false && "decodeSlow mismatch");
      }
    }
    std::printf("  PASS bpv=%d (decodeSlow path)\n", bpv);
  }
}

// ---------------------------------------------------------------------------
// Test: decodeTo32 round-trip for selected bpvs
// decodeTo32 leaves values packed 2-per-long.
// We verify: for bpv <= 16, high 32 bits = values[0..63], low 32 bits = values[64..127].
// For bpv 17..24 no expand happens — longs[0..63] already holds packed pairs.
// ---------------------------------------------------------------------------
static void test_decodeto32_bpv4() {
  ForUtil fu;
  const int N = ForUtil::BLOCK_SIZE;

  // bpv=4 -> nextPrimitive=8. After expand8To32:
  // longs[0..15] has high=values[0..15], low=values[64..79]
  // etc. (see Java decodeTo32 + expand8To32 comments)
  int64_t input[N];
  for (int i = 0; i < N; ++i) input[i] = i % 16;  // fits in 4 bits

  MemOut out;
  fu.encode(input, 4, out);

  MemIn in(out.bytes);
  int64_t decoded64[64];
  fu.decodeTo32(4, in, decoded64);

  // Verify packing: decoded64[i] = (input[i] << 32) | input[i+64]  for i in 0..63
  // Validate by unpacking
  for (int i = 0; i < 64; ++i) {
    int64_t hi = (decoded64[i] >> 32) & INT64_C(0xFFFFFFFF);
    int64_t lo = decoded64[i] & INT64_C(0xFFFFFFFF);
    assert(hi == input[i]      && "decodeTo32 bpv=4 hi mismatch");
    assert(lo == input[i + 64] && "decodeTo32 bpv=4 lo mismatch");
  }
  std::printf("  PASS decodeTo32 bpv=4\n");
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main() {
  std::printf("test_for_util_main: running ForUtil round-trip tests\n");

  // Hand-crafted targeted tests
  test_bpv1();
  test_bpv8();
  test_bpv_slow();
  test_decodeto32_bpv4();

  // Round-trip encode+decode for all bpvs 1..31 (bpv=32 is out-of-range for MASKS32[32])
  std::printf("Round-trip encode/decode for bpv 1..31:\n");
  for (int bpv = 1; bpv <= 31; ++bpv) {
    check_roundtrip(bpv, "round-trip");
  }

  std::printf("test_for_util_main: all tests passed\n");
  return 0;
}
