#include "store/BufferedChecksum.hpp"
#include "store/BufferedChecksumIndexInput.hpp"
#include "store/BufferedIndexOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace lucene::store;

static void test_crc32_empty() {
  BufferedChecksum c;
  assert(c.getValue() == 0);  // zlib CRC32 of empty input is 0
}

static void test_crc32_known_vector() {
  BufferedChecksum c;
  const char* s = "123456789";
  c.update(reinterpret_cast<const uint8_t*>(s), 9);
  assert(c.getValue() == 0xCBF43926UL);
}

static void test_crc32_incremental() {
  BufferedChecksum a;
  BufferedChecksum b;
  const uint8_t data[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  a.update(data, sizeof(data));
  for (uint8_t byte : data) b.update(byte);
  assert(a.getValue() == b.getValue());
}

class VectorOutput : public BufferedIndexOutput {
 public:
  std::vector<uint8_t> sink;
  explicit VectorOutput(std::string name) : BufferedIndexOutput(name, name) {}
  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    if (static_cast<int64_t>(sink.size()) < pos + static_cast<int64_t>(len)) {
      sink.resize(pos + len);
    }
    std::memcpy(sink.data() + pos, buf, len);
  }
  void close() override { flush(); }
};

static void test_output_checksum_matches() {
  VectorOutput out("test");
  const char* s = "123456789";
  out.writeBytes(reinterpret_cast<const uint8_t*>(s), 9);
  out.close();
  assert(out.getChecksum() == static_cast<int64_t>(0xCBF43926UL));
}

int main() {
  test_crc32_empty();
  test_crc32_known_vector();
  test_crc32_incremental();
  test_output_checksum_matches();
  std::printf("test_checksum_io_main: all 4 tests passed\n");
  return 0;
}
