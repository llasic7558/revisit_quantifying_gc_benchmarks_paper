#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include "util/packed/MonotonicBlockPackedReader.hpp"
#include "util/packed/MonotonicBlockPackedWriter.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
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

static void test_linear_sequence() {
  const int N = 1000;
  MemOut out;
  MonotonicBlockPackedWriter w(&out, 64);
  for (int i = 0; i < N; i++) w.add(static_cast<int64_t>(i) * 7);
  w.finish();

  MemIn in(out.bytes);
  MonotonicBlockPackedReader r(&in, 64, N);
  for (int i = 0; i < N; i++) {
    int64_t got = r.get(i);
    assert(got == static_cast<int64_t>(i) * 7);
  }
}

static void test_jittered_monotonic() {
  const int N = 500;
  std::vector<int64_t> vals;
  int64_t cur = 0;
  for (int i = 0; i < N; i++) {
    cur += (i % 3) + 1;
    vals.push_back(cur);
  }

  MemOut out;
  MonotonicBlockPackedWriter w(&out, 64);
  for (auto v : vals) w.add(v);
  w.finish();

  MemIn in(out.bytes);
  MonotonicBlockPackedReader r(&in, 64, N);
  for (int i = 0; i < N; i++) assert(r.get(i) == vals[i]);
}

int main() {
  test_linear_sequence();
  test_jittered_monotonic();
  std::printf("test_monotonic_packed_main: all 2 tests passed\n");
  return 0;
}
