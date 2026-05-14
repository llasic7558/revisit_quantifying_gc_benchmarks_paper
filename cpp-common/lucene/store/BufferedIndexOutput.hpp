#pragma once

#include <cstdint>
#include <vector>

#include "BufferedChecksum.hpp"
#include "IndexOutput.hpp"

namespace lucene::store {

class BufferedIndexOutput : public IndexOutput {
 public:
  static constexpr size_t BUFFER_SIZE = 16384;

  BufferedIndexOutput(std::string resourceDesc, std::string name,
                      size_t bufferSize = BUFFER_SIZE);

  void writeByte(uint8_t b) override;
  void writeBytes(const uint8_t* src, size_t len) override;
  int64_t getFilePointer() const override;
  int64_t getChecksum() const override;

  virtual void writeInternal(int64_t pos, const uint8_t* buf, size_t len) = 0;

  void flush();

 protected:
  std::vector<uint8_t> buffer;
  size_t bufferPos = 0;
  int64_t filePos = 0;
  BufferedChecksum checksum_;
};

}  // namespace lucene::store
