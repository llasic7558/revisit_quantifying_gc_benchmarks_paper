#include "util/fst/ByteSequenceOutputs.hpp"
#include "util/fst/BytesStore.hpp"
#include "util/fst/ForwardBytesReader.hpp"
#include "util/fst/ReverseBytesReader.hpp"
#include "BytesRef.hpp"

// Use a simple in-memory DataOutput/DataInput for round-trip tests.
// Re-use the pattern from test_codec_util_main.cpp (VectorOutput/VectorInput).
#include "store/DataInput.hpp"
#include "store/DataOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace lucene::util::fst;
using lucene::BytesRef;

// ---------------------------------------------------------------------------
// Minimal in-memory DataOutput / DataInput for testing
// ---------------------------------------------------------------------------

class VecOut : public lucene::store::DataOutput {
 public:
  std::vector<uint8_t> buf;
  void writeByte(uint8_t b) override { buf.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    buf.insert(buf.end(), src, src + len);
  }
};

class VecIn : public lucene::store::DataInput {
 public:
  const std::vector<uint8_t>& buf;
  size_t pos = 0;
  explicit VecIn(const std::vector<uint8_t>& b) : buf(b) {}
  uint8_t readByte() override { return buf[pos++]; }
  void readBytes(uint8_t* dst, size_t len) override {
    std::memcpy(dst, buf.data() + pos, len);
    pos += len;
  }
  void skipBytes(size_t n) override { pos += n; }
  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<VecIn>(buf);
    c->pos = pos;
    return c;
  }
};

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

static void test_singleton_identity() {
  ByteSequenceOutputs& a = ByteSequenceOutputs::getSingleton();
  ByteSequenceOutputs& b = ByteSequenceOutputs::getSingleton();
  assert(&a == &b);
}

static void test_no_output_is_empty() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  const BytesRef& no = bso.getNoOutput();
  assert(no.length == 0);
  assert(no.offset == 0);
}

static void test_write_read_roundtrip() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  // Write "hello"
  BytesRef hello(std::string("hello"));
  VecOut out;
  bso.write(hello, out);

  VecIn in(out.buf);
  BytesRef got = bso.read(in);
  assert(got.length == 5);
  assert(got.offset == 0);
  assert(got.bytes[0] == 'h');
  assert(got.bytes[4] == 'o');
}

static void test_write_read_empty() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  const BytesRef& no = bso.getNoOutput();

  VecOut out;
  bso.write(no, out);

  VecIn in(out.buf);
  BytesRef got = bso.read(in);
  assert(got.length == 0);
}

static void test_common_prefix() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  BytesRef foobar(std::string("foobar"));
  BytesRef food(std::string("food"));

  BytesRef c = bso.common(foobar, food);
  // common prefix of "foobar" and "food" is "foo" (3 bytes)
  assert(c.length == 3);
  assert(c.bytes[c.offset + 0] == 'f');
  assert(c.bytes[c.offset + 1] == 'o');
  assert(c.bytes[c.offset + 2] == 'o');
}

static void test_common_no_prefix() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  BytesRef a(std::string("abc"));
  BytesRef b(std::string("xyz"));

  BytesRef c = bso.common(a, b);
  assert(c.length == 0);  // NO_OUTPUT
}

static void test_common_prefix_is_full_first() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  BytesRef foo(std::string("foo"));
  BytesRef foobar(std::string("foobar"));
  BytesRef c = bso.common(foo, foobar);
  // output1 "foo" is a prefix of "foobar", so common returns output1 exactly
  assert(c.length == 3);
  assert(c.bytes[c.offset] == 'f');
}

static void test_common_prefix_is_full_second() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  // output2 "foo" is a proper prefix of output1 "foobar": should return "foo".
  BytesRef foobar(std::string("foobar"));
  BytesRef foo(std::string("foo"));
  BytesRef c = bso.common(foobar, foo);
  assert(c.length == 3);
  assert(c.bytes[c.offset + 0] == 'f');
  assert(c.bytes[c.offset + 1] == 'o');
  assert(c.bytes[c.offset + 2] == 'o');
}

static void test_subtract_with_no_output_inc() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  // subtract(output, NO_OUTPUT) should return output unchanged.
  BytesRef foo(std::string("foo"));
  BytesRef rem = bso.subtract(foo, bso.getNoOutput());
  assert(rem.length == 3);
  assert(rem.bytes[rem.offset + 0] == 'f');
  assert(rem.bytes[rem.offset + 1] == 'o');
  assert(rem.bytes[rem.offset + 2] == 'o');
}

static void test_subtract_removes_prefix() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  BytesRef foobar(std::string("foobar"));
  BytesRef foo(std::string("foo"));

  BytesRef rem = bso.subtract(foobar, foo);
  // "foobar" - "foo" = "bar"
  assert(rem.length == 3);
  assert(rem.bytes[rem.offset + 0] == 'b');
  assert(rem.bytes[rem.offset + 1] == 'a');
  assert(rem.bytes[rem.offset + 2] == 'r');
}

static void test_subtract_entire() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  BytesRef foo(std::string("foo"));
  BytesRef foo2(std::string("foo"));

  BytesRef rem = bso.subtract(foo, foo2);
  assert(rem.length == 0);  // NO_OUTPUT
}

static void test_add_concatenates() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  BytesRef foo(std::string("foo"));
  BytesRef bar(std::string("bar"));

  BytesRef result = bso.add(foo, bar);
  assert(result.length == 6);
  assert(result.bytes[0] == 'f');
  assert(result.bytes[3] == 'b');
  assert(result.bytes[5] == 'r');
}

static void test_add_with_no_output_prefix() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  const BytesRef& no = bso.getNoOutput();
  BytesRef bar(std::string("bar"));

  BytesRef r1 = bso.add(no, bar);
  assert(r1.length == 3);  // returns bar

  BytesRef r2 = bso.add(bar, no);
  assert(r2.length == 3);  // returns bar (prefix)
}

static void test_skip_output() {
  auto& bso = ByteSequenceOutputs::getSingleton();

  BytesRef hello(std::string("hello"));
  VecOut out;
  bso.write(hello, out);
  bso.write(hello, out);  // write twice

  VecIn in(out.buf);
  bso.skipOutput(in);  // skip first
  BytesRef got = bso.read(in);  // read second
  assert(got.length == 5);
}

static void test_output_to_string() {
  auto& bso = ByteSequenceOutputs::getSingleton();
  std::vector<uint8_t> raw = {0xDE, 0xAD, 0xBE};
  BytesRef b(raw, 0, 3);
  std::string s = bso.outputToString(b);
  assert(!s.empty());
  // Should contain "de" "ad" "be"
  assert(s.find("de") != std::string::npos);
  assert(s.find("ad") != std::string::npos);
  assert(s.find("be") != std::string::npos);
}

// ---------------------------------------------------------------------------
// BytesStore tests
// ---------------------------------------------------------------------------

static void test_bytes_store_sequential_write_forward_read() {
  BytesStore bs(8);  // 256-byte blocks

  // Write 10 bytes sequentially.
  uint8_t data[10] = {0,1,2,3,4,5,6,7,8,9};
  bs.writeBytes(data, 10);

  assert(bs.getPosition() == 10);

  // Read forward from start.
  auto rdr = bs.getForwardReader();
  rdr->setPosition(0);
  for (int i = 0; i < 10; ++i) {
    assert(rdr->readByte() == static_cast<uint8_t>(i));
  }
}

static void test_bytes_store_reverse_read() {
  BytesStore bs(8);

  uint8_t data[5] = {10, 20, 30, 40, 50};
  bs.writeBytes(data, 5);

  // Reverse reader: set position to last byte (index 4), reads go 4,3,2,1,0.
  auto rdr = bs.getReverseReader();
  rdr->setPosition(4);
  assert(rdr->readByte() == 50);
  assert(rdr->readByte() == 40);
  assert(rdr->readByte() == 30);
  assert(rdr->readByte() == 20);
  assert(rdr->readByte() == 10);
}

static void test_bytes_store_multi_block() {
  // Use a tiny block size (4 bytes) to test block boundary crossing.
  BytesStore bs(2);  // 1 << 2 = 4-byte blocks

  // Write 12 bytes spanning 3 full blocks.
  for (uint8_t i = 0; i < 12; ++i) {
    bs.writeByte(i);
  }
  assert(bs.getPosition() == 12);

  auto fwd = bs.getForwardReader();
  fwd->setPosition(0);
  for (int i = 0; i < 12; ++i) {
    assert(fwd->readByte() == static_cast<uint8_t>(i));
  }

  auto rev = bs.getReverseReader(false);  // force multi-block path
  rev->setPosition(11);
  for (int i = 11; i >= 0; --i) {
    assert(rev->readByte() == static_cast<uint8_t>(i));
  }
}

static void test_bytes_store_copy_bytes_out() {
  BytesStore bs(8);
  uint8_t data[6] = {'a','b','c','d','e','f'};
  bs.writeBytes(data, 6);

  uint8_t dst[6] = {};
  bs.copyBytes(0, dst, 0, 6);
  for (int i = 0; i < 6; ++i) {
    assert(dst[i] == data[i]);
  }
}

static void test_bytes_store_absolute_write() {
  BytesStore bs(8);
  uint8_t data[5] = {1,2,3,4,5};
  bs.writeBytes(data, 5);

  // Overwrite byte at position 2 with 99.
  bs.writeByte(static_cast<int64_t>(2), 99);

  auto fwd = bs.getForwardReader();
  fwd->setPosition(2);
  assert(fwd->readByte() == 99);
}

static void test_bytes_store_truncate() {
  BytesStore bs(8);
  for (uint8_t i = 0; i < 20; ++i) bs.writeByte(i);
  assert(bs.getPosition() == 20);

  bs.truncate(10);
  assert(bs.getPosition() == 10);

  auto fwd = bs.getForwardReader();
  fwd->setPosition(0);
  for (int i = 0; i < 10; ++i) {
    assert(fwd->readByte() == static_cast<uint8_t>(i));
  }
}

static void test_bytes_store_write_to() {
  BytesStore bs(8);
  uint8_t data[4] = {0xDE, 0xAD, 0xBE, 0xEF};
  bs.writeBytes(data, 4);

  VecOut out;
  bs.writeTo(out);
  assert(out.buf.size() >= 4);
  assert(out.buf[0] == 0xDE);
  assert(out.buf[3] == 0xEF);
}

static void test_bytes_store_forward_reader_readbytes() {
  BytesStore bs(8);
  uint8_t data[8] = {10,20,30,40,50,60,70,80};
  bs.writeBytes(data, 8);

  auto fwd = bs.getForwardReader();
  fwd->setPosition(0);
  uint8_t dst[8] = {};
  fwd->readBytes(dst, 8);
  for (int i = 0; i < 8; ++i) {
    assert(dst[i] == data[i]);
  }
}

// ---------------------------------------------------------------------------
// ForwardBytesReader / ReverseBytesReader direct tests
// ---------------------------------------------------------------------------

static void test_forward_bytes_reader() {
  std::vector<uint8_t> v = {1,2,3,4,5};
  ForwardBytesReader r(v);
  r.setPosition(0);
  assert(r.reversed() == false);
  assert(r.readByte() == 1);
  assert(r.getPosition() == 1);
  r.skipBytes(2);
  assert(r.readByte() == 4);
}

static void test_reverse_bytes_reader() {
  std::vector<uint8_t> v = {1,2,3,4,5};
  ReverseBytesReader r(v);
  r.setPosition(4);
  assert(r.reversed() == true);
  assert(r.readByte() == 5);
  assert(r.getPosition() == 3);
  assert(r.readByte() == 4);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  test_singleton_identity();
  test_no_output_is_empty();
  test_write_read_roundtrip();
  test_write_read_empty();
  test_common_prefix();
  test_common_no_prefix();
  test_common_prefix_is_full_first();
  test_common_prefix_is_full_second();
  test_subtract_removes_prefix();
  test_subtract_entire();
  test_subtract_with_no_output_inc();
  test_add_concatenates();
  test_add_with_no_output_prefix();
  test_skip_output();
  test_output_to_string();

  test_bytes_store_sequential_write_forward_read();
  test_bytes_store_reverse_read();
  test_bytes_store_multi_block();
  test_bytes_store_copy_bytes_out();
  test_bytes_store_absolute_write();
  test_bytes_store_truncate();
  test_bytes_store_write_to();
  test_bytes_store_forward_reader_readbytes();

  test_forward_bytes_reader();
  test_reverse_bytes_reader();

  std::printf("test_fst_outputs_main: all 24 tests passed\n");
  return 0;
}
