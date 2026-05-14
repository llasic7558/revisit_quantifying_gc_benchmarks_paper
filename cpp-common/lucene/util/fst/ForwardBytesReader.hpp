#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/ForwardBytesReader.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "BytesReader.hpp"

#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace lucene::util::fst {

/** Reads forward from a single byte[]. */
class ForwardBytesReader final : public BytesReader {
 public:
  explicit ForwardBytesReader(const std::vector<uint8_t>& bytes)
      : bytes_(bytes), pos_(0) {}

  uint8_t readByte() override { return bytes_[pos_++]; }

  void readBytes(uint8_t* dst, size_t len) override {
    std::memcpy(dst, bytes_.data() + pos_, len);
    pos_ += static_cast<int64_t>(len);
  }

  void skipBytes(size_t count) override {
    pos_ += static_cast<int64_t>(count);
  }

  int64_t getPosition() const override { return pos_; }
  void setPosition(int64_t pos) override { pos_ = pos; }
  bool reversed() const override { return false; }

  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<ForwardBytesReader>(bytes_);
    c->pos_ = pos_;
    return c;
  }

 private:
  const std::vector<uint8_t>& bytes_;
  int64_t pos_;
};

}  // namespace lucene::util::fst
