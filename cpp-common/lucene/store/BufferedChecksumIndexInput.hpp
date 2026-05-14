#pragma once

#include <memory>

#include "BufferedChecksum.hpp"
#include "ChecksumIndexInput.hpp"

namespace lucene::store {

class BufferedChecksumIndexInput : public ChecksumIndexInput {
 public:
  explicit BufferedChecksumIndexInput(std::shared_ptr<IndexInput> main);

  uint8_t readByte() override;
  void readBytes(uint8_t* dst, size_t len) override;
  int64_t getFilePointer() const override;
  int64_t length() const override;
  int64_t getChecksum() const override;

  std::shared_ptr<DataInput> clone() const override;
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw lucene::UnsupportedOperationException(
        "BufferedChecksumIndexInput.slice not supported");
  }
  void close() override;

 private:
  std::shared_ptr<IndexInput> main_;
  BufferedChecksum checksum_;
};

}  // namespace lucene::store
