#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "IndexInput.hpp"

namespace lucene::store {

class BufferedIndexInput : public IndexInput {
 public:
  static constexpr size_t BUFFER_SIZE = 1024;

  explicit BufferedIndexInput(std::string resourceDesc, size_t bufferSize = BUFFER_SIZE);

  uint8_t readByte() override;
  void readBytes(uint8_t* dst, size_t len) override;
  int64_t getFilePointer() const override;
  void seek(int64_t pos) override;

  virtual void readInternal(int64_t pos, uint8_t* buf, size_t len) = 0;

 protected:
  std::vector<uint8_t> buffer;
  int64_t bufferStart = 0;
  size_t bufferPos = 0;
  size_t bufferLen = 0;

  void refill();
};

}  // namespace lucene::store
