#include "codecs/CodecUtil.hpp"
#include "CorruptIndexException.hpp"
#include "index/IndexFileNames.hpp"
#include "store/BufferedChecksumIndexInput.hpp"
#include "store/BufferedIndexOutput.hpp"
#include "store/IndexInput.hpp"

#include <array>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <utility>

using namespace lucene::store;
using namespace lucene::codecs;
using namespace lucene::index;

namespace {

class VectorOutput : public BufferedIndexOutput {
 public:
  std::vector<uint8_t> sink;
  explicit VectorOutput(std::string name) : BufferedIndexOutput(name, name) {}
  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    if (static_cast<int64_t>(sink.size()) < pos + static_cast<int64_t>(len)) sink.resize(pos + len);
    std::memcpy(sink.data() + pos, buf, len);
  }
  void close() override { flush(); }
};

class VectorInput : public IndexInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos_ = 0;
  explicit VectorInput(const std::vector<uint8_t>& s, std::string name = "test")
      : IndexInput(std::move(name)), src(s) {}
  uint8_t readByte() override {
    if (pos_ >= src.size()) throw lucene::EOFException("VectorInput EOF");
    return src[pos_++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    if (pos_ + n > src.size()) throw lucene::EOFException("VectorInput EOF");
    std::memcpy(dst, src.data() + pos_, n);
    pos_ += n;
  }
  int64_t getFilePointer() const override { return static_cast<int64_t>(pos_); }
  void seek(int64_t p) override { pos_ = static_cast<size_t>(p); }
  int64_t length() const override { return static_cast<int64_t>(src.size()); }
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw lucene::UnsupportedOperationException("slice");
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<VectorInput>(src, resourceDescription);
    c->pos_ = pos_;
    return c;
  }
  void close() override {}
};

}  // namespace

static void test_header_roundtrip() {
  VectorOutput out("t");
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; i++) id[i] = static_cast<uint8_t>(i + 1);
  CodecUtil::writeIndexHeader(out, "MyCodec", 2, id.data(), "");
  out.close();

  auto in = std::make_shared<VectorInput>(out.sink);
  int v = CodecUtil::checkIndexHeader(*in, "MyCodec", 2, 2, id.data(), "");
  assert(v == 2);
}

static void test_header_with_suffix() {
  VectorOutput out("t");
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; i++) id[i] = static_cast<uint8_t>(i);
  CodecUtil::writeIndexHeader(out, "Lucene90", 0, id.data(), "Lucene90_0");
  out.close();

  auto in = std::make_shared<VectorInput>(out.sink);
  int v = CodecUtil::checkIndexHeader(*in, "Lucene90", 0, 0, id.data(), "Lucene90_0");
  assert(v == 0);
}

static void test_full_file_with_footer() {
  VectorOutput out("t");
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; i++) id[i] = static_cast<uint8_t>(0xA0 + i);
  CodecUtil::writeIndexHeader(out, "Test", 1, id.data(), "");
  out.writeInt(static_cast<int32_t>(0xDEADBEEF));
  out.writeLong(0x123456789ABCDEF0LL);
  CodecUtil::writeFooter(out);
  out.close();

  auto raw = std::make_shared<VectorInput>(out.sink);
  auto in = std::make_shared<BufferedChecksumIndexInput>(raw);
  int v = CodecUtil::checkIndexHeader(*in, "Test", 1, 1, id.data(), "");
  assert(v == 1);
  assert(in->readInt() == static_cast<int32_t>(0xDEADBEEF));
  assert(in->readLong() == 0x123456789ABCDEF0LL);
  CodecUtil::checkFooter(*in);  // throws on mismatch
}

static void test_codec_mismatch_throws() {
  VectorOutput out("t");
  std::array<uint8_t, 16> id{};
  CodecUtil::writeIndexHeader(out, "Right", 1, id.data(), "");
  out.close();

  auto in = std::make_shared<VectorInput>(out.sink);
  bool threw = false;
  try {
    CodecUtil::checkIndexHeader(*in, "Wrong", 1, 1, id.data(), "");
  } catch (const lucene::CorruptIndexException&) {
    threw = true;
  }
  assert(threw);
}

static void test_version_too_old_throws() {
  VectorOutput out("t");
  std::array<uint8_t, 16> id{};
  CodecUtil::writeIndexHeader(out, "C", 1, id.data(), "");
  out.close();

  auto in = std::make_shared<VectorInput>(out.sink);
  bool threw = false;
  try {
    CodecUtil::checkIndexHeader(*in, "C", 5, 10, id.data(), "");
  } catch (const lucene::IndexFormatTooOldException&) {
    threw = true;
  }
  assert(threw);
}

static void test_segment_filenames() {
  assert(IndexFileNames::segmentFileName("_0", "", "si") == "_0.si");
  assert(IndexFileNames::segmentFileName("_5", "Lucene90_0", "tim") == "_5_Lucene90_0.tim");
  assert(IndexFileNames::segmentFileName("_3", "", "") == "_3");
  assert(IndexFileNames::stripExtension("_0.si") == "_0");
  assert(IndexFileNames::stripExtension("_0_X_0.tim") == "_0_X_0");
  assert(IndexFileNames::parseSegmentName("_0_Lucene90_0.tim") == "_0");
  assert(IndexFileNames::parseSegmentName("_42.si") == "_42");
  assert(IndexFileNames::matchesExtension("_0.tim", "tim"));
  assert(!IndexFileNames::matchesExtension("_0.tim", "tip"));
}

static void test_file_name_from_generation() {
  assert(IndexFileNames::fileNameFromGeneration("segments", "", 0) == "segments");
  assert(IndexFileNames::fileNameFromGeneration("segments", "", 5) == "segments_5");
  // Base 36: 36 -> "10"
  assert(IndexFileNames::fileNameFromGeneration("segments", "", 36) == "segments_10");
}

int main() {
  test_header_roundtrip();
  test_header_with_suffix();
  test_full_file_with_footer();
  test_codec_mismatch_throws();
  test_version_too_old_throws();
  test_segment_filenames();
  test_file_name_from_generation();
  std::printf("test_codec_util_main: all 7 tests passed\n");
  return 0;
}
