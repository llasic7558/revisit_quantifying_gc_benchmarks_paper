#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include "util/packed/DirectReader.hpp"
#include "util/packed/DirectWriter.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

using namespace lucene::store;
using namespace lucene::util::packed;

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
}

static void test_width(int bpv) {
  const int N = 200;
  int64_t mask = bpv >= 64 ? -1LL : (1LL << bpv) - 1LL;
  std::mt19937_64 rng(static_cast<uint64_t>(bpv));
  std::vector<int64_t> vals(N);
  for (int i = 0; i < N; i++) vals[i] = static_cast<int64_t>(rng() & static_cast<uint64_t>(mask));

  MemOut out;
  DirectWriter w(&out, N, bpv);
  for (int i = 0; i < N; i++) w.add(vals[i]);
  w.finish();

  MemIn in(out.bytes);
  auto reader = DirectReader::getInstance(&in, bpv, 0);
  for (int i = 0; i < N; i++) {
    int64_t got = reader->get(i);
    assert(got == vals[i]);
  }
}

int main() {
  for (int bpv : {1, 2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64}) test_width(bpv);
  std::printf("test_direct_packed_main: all supported widths passed\n");
  return 0;
}
