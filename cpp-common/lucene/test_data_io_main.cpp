#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <memory>

namespace lucene::store {

// Test helper: in-memory DataInput/DataOutput backed by a shared byte buffer.
class MemoryDataOutput : public DataOutput {
 public:
  std::vector<uint8_t> bytes;
  void writeByte(uint8_t b) override { bytes.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    bytes.insert(bytes.end(), src, src + len);
  }
};

class MemoryDataInput : public DataInput {
 public:
  const std::vector<uint8_t>& bytes;
  size_t pos = 0;
  explicit MemoryDataInput(const std::vector<uint8_t>& b) : bytes(b) {}
  uint8_t readByte() override {
    if (pos >= bytes.size()) throw EOFException("MemoryDataInput EOF");
    return bytes[pos++];
  }
  void readBytes(uint8_t* dst, size_t len) override {
    if (pos + len > bytes.size()) throw EOFException("MemoryDataInput EOF");
    std::memcpy(dst, bytes.data() + pos, len);
    pos += len;
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<MemoryDataInput>(bytes);
    c->pos = pos;
    return c;
  }
};

}  // namespace lucene::store

using namespace lucene::store;

static void test_byte_roundtrip() {
  MemoryDataOutput out;
  for (int i = 0; i < 256; i++) out.writeByte(static_cast<uint8_t>(i));
  MemoryDataInput in(out.bytes);
  for (int i = 0; i < 256; i++) assert(in.readByte() == static_cast<uint8_t>(i));
}

static void test_int_roundtrip() {
  MemoryDataOutput out;
  int32_t values[] = {0, 1, -1, 0x7FFFFFFF, static_cast<int32_t>(0x80000000U),
                     static_cast<int32_t>(0xABCDEF01U)};
  for (int32_t v : values) out.writeInt(v);
  MemoryDataInput in(out.bytes);
  for (int32_t v : values) assert(in.readInt() == v);
  assert(out.bytes.size() == sizeof(values));  // exactly 4 bytes each
}

static void test_long_roundtrip() {
  MemoryDataOutput out;
  int64_t values[] = {0LL, 1LL, -1LL, 0x7FFFFFFFFFFFFFFFLL,
                      static_cast<int64_t>(0x8000000000000000ULL),
                      static_cast<int64_t>(0xFEEDFACEBEEFCAFEULL)};
  for (int64_t v : values) out.writeLong(v);
  MemoryDataInput in(out.bytes);
  for (int64_t v : values) assert(in.readLong() == v);
}

static void test_vint_roundtrip() {
  MemoryDataOutput out;
  int32_t values[] = {0, 1, 127, 128, 16383, 16384, 0x7FFFFFFF};
  for (int32_t v : values) out.writeVInt(v);

  std::vector<uint8_t> expected = {0x00, 0x01, 0x7F, 0x80, 0x01, 0xFF, 0x7F,
                                    0x80, 0x80, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x07};
  assert(out.bytes == expected);

  MemoryDataInput in(out.bytes);
  for (int32_t v : values) assert(in.readVInt() == v);
}

static void test_vlong_roundtrip() {
  MemoryDataOutput out;
  int64_t values[] = {0LL, 1LL, 127LL, 128LL, 0x7FFFFFFFFFFFFFFFLL};
  for (int64_t v : values) out.writeVLong(v);
  MemoryDataInput in(out.bytes);
  for (int64_t v : values) assert(in.readVLong() == v);
}

static void test_string_roundtrip() {
  MemoryDataOutput out;
  out.writeString("");
  out.writeString("hello");
  out.writeString("λucene unicode ✓");
  MemoryDataInput in(out.bytes);
  assert(in.readString() == "");
  assert(in.readString() == "hello");
  assert(in.readString() == "λucene unicode ✓");
}

static void test_short_roundtrip() {
  MemoryDataOutput out;
  int16_t values[] = {0, 1, -1, 32767, -32768, 0x0ABC};
  for (int16_t v : values) out.writeShort(v);
  MemoryDataInput in(out.bytes);
  for (int16_t v : values) assert(in.readShort() == v);
  assert(out.bytes.size() == sizeof(values));
}

int main() {
  test_byte_roundtrip();
  test_short_roundtrip();
  test_int_roundtrip();
  test_long_roundtrip();
  test_vint_roundtrip();
  test_vlong_roundtrip();
  test_string_roundtrip();
  std::printf("test_data_io_main: all 7 tests passed\n");
  return 0;
}
