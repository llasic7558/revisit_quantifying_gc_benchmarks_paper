// Phase 4 Task 9 — test_lz4_compress_main.cpp
//
// Round-trip tests for LZ4::compress + LZ4::decompress.

#include "codecs/lucene90/compressing/LZ4.hpp"
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include <stdexcept>

using namespace lucene::store;
using namespace lucene::codecs::lucene90::compressing;

namespace {

class VecOut : public DataOutput {
 public:
  std::vector<uint8_t> buf;
  void writeByte(uint8_t b) override { buf.push_back(b); }
  void writeBytes(const uint8_t* src, size_t n) override {
    buf.insert(buf.end(), src, src + n);
  }
};

class VecIn : public DataInput {
 public:
  const uint8_t* data_;
  size_t size_;
  size_t pos_ = 0;
  VecIn(const uint8_t* data, size_t size) : data_(data), size_(size) {}
  uint8_t readByte() override {
    if (pos_ >= size_) throw std::runtime_error("VecIn EOF");
    return data_[pos_++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    if (pos_ + n > size_) throw std::runtime_error("VecIn EOF");
    std::memcpy(dst, data_ + pos_, n);
    pos_ += n;
  }
  std::shared_ptr<DataInput> clone() const override {
    return std::make_shared<VecIn>(*this);
  }
};

bool roundtrip(const std::vector<uint8_t>& original, const char* label) {
  std::printf("  %s (%zu bytes)... ", label, original.size());
  std::fflush(stdout);

  VecOut out;
  LZ4::FastCompressionHashTable ht;
  LZ4::compress(original.data(), 0,
                static_cast<int32_t>(original.size()), out, ht);

  VecIn in(out.buf.data(), out.buf.size());
  std::vector<uint8_t> dec(original.size());
  LZ4::decompress(in, static_cast<int>(original.size()), dec.data(), 0);

  if (original != dec) {
    std::printf("FAIL: round-trip mismatch\n");
    return false;
  }
  std::printf("OK (compressed %zu -> %zu)\n", original.size(), out.buf.size());
  return true;
}

}  // namespace

int main() {
  std::printf("LZ4 compress round-trip tests\n");
  std::printf("=============================\n\n");

  bool all_pass = true;

  // Test 1: highly compressible — all zeros
  {
    std::vector<uint8_t> z(64, 0);
    all_pass = roundtrip(z, "all zeros") && all_pass;
  }

  // Test 2: incompressible — random
  {
    std::vector<uint8_t> r(1024);
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(0, 255);
    for (auto& b : r) b = static_cast<uint8_t>(dist(rng));
    all_pass = roundtrip(r, "random 1KB") && all_pass;
  }

  // Test 3: text — high redundancy
  {
    std::vector<uint8_t> t;
    const char* text =
        "The quick brown fox jumps over the lazy dog. "
        "Lorem ipsum dolor sit amet, consectetur adipiscing elit. "
        "Sed do eiusmod tempor incididunt ut labore et dolore magna aliqua. ";
    while (t.size() < 1024) {
      for (const char* p = text; *p; ++p) t.push_back(static_cast<uint8_t>(*p));
    }
    t.resize(1024);
    all_pass = roundtrip(t, "latin text 1KB") && all_pass;
  }

  // Test 4: small input that bypasses match search
  {
    std::vector<uint8_t> s = {1, 2, 3, 4, 5, 6, 7, 8};
    all_pass = roundtrip(s, "tiny 8 bytes") && all_pass;
  }

  std::printf("\n");
  if (!all_pass) {
    std::printf("Some tests failed!\n");
    return 1;
  }
  std::printf("All tests passed!\n");
  return 0;
}
