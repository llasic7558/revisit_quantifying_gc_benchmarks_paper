#include "store/BufferedIndexInput.hpp"
#include "store/BufferedIndexOutput.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace lucene::store {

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

class VectorInput : public BufferedIndexInput {
 public:
  const std::vector<uint8_t>& src;
  explicit VectorInput(const std::vector<uint8_t>& s, std::string name)
      : BufferedIndexInput(name), src(s) {}
  void readInternal(int64_t pos, uint8_t* buf, size_t len) override {
    if (pos + static_cast<int64_t>(len) > static_cast<int64_t>(src.size())) {
      throw EOFException("VectorInput EOF");
    }
    std::memcpy(buf, src.data() + pos, len);
  }
  int64_t length() const override { return static_cast<int64_t>(src.size()); }
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw UnsupportedOperationException("VectorInput.slice not implemented in test");
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<VectorInput>(src, resourceDescription);
    c->seek(const_cast<VectorInput*>(this)->getFilePointer());
    return c;
  }
  void close() override {}
};

}  // namespace lucene::store

using namespace lucene::store;

static void test_spanning_reads() {
  VectorOutput out("test");
  for (int i = 0; i < 10000; i++) out.writeInt(i);
  out.close();

  VectorInput in(out.sink, "test");
  for (int i = 0; i < 10000; i++) assert(in.readInt() == i);
}

static void test_seek() {
  VectorOutput out("test");
  for (int i = 0; i < 1000; i++) out.writeInt(i);
  out.close();

  VectorInput in(out.sink, "test");
  in.seek(500 * 4);
  assert(in.readInt() == 500);
  in.seek(0);
  assert(in.readInt() == 0);
  in.seek(999 * 4);
  assert(in.readInt() == 999);
}

static void test_file_pointer_progresses() {
  VectorOutput out("test");
  assert(out.getFilePointer() == 0);
  out.writeByte(0xAB);
  assert(out.getFilePointer() == 1);
  out.writeInt(static_cast<int32_t>(0xCAFEBABE));
  assert(out.getFilePointer() == 5);
  out.close();

  VectorInput in(out.sink, "test");
  assert(in.getFilePointer() == 0);
  assert(in.readByte() == 0xAB);
  assert(in.getFilePointer() == 1);
  assert(in.readInt() == static_cast<int32_t>(0xCAFEBABE));
  assert(in.getFilePointer() == 5);
}

int main() {
  test_spanning_reads();
  test_seek();
  test_file_pointer_progresses();
  std::printf("test_buffered_io_main: all 3 tests passed\n");
  return 0;
}
