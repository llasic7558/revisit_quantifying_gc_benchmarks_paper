#include "BufferedIndexOutput.hpp"

#include <cstring>
#include <utility>

namespace lucene::store {

BufferedIndexOutput::BufferedIndexOutput(std::string resourceDesc, std::string name,
                                         size_t bufferSize)
    : IndexOutput(std::move(resourceDesc), std::move(name)), buffer(bufferSize) {}

void BufferedIndexOutput::writeByte(uint8_t b) {
  if (bufferPos >= buffer.size()) flush();
  buffer[bufferPos++] = b;
  filePos++;
  checksum_.update(b);
}

void BufferedIndexOutput::writeBytes(const uint8_t* src, size_t len) {
  checksum_.update(src, len);
  if (bufferPos + len > buffer.size()) {
    flush();
    if (len >= buffer.size()) {
      writeInternal(filePos, src, len);
      filePos += len;
      return;
    }
  }
  std::memcpy(buffer.data() + bufferPos, src, len);
  bufferPos += len;
  filePos += len;
}

void BufferedIndexOutput::flush() {
  if (bufferPos == 0) return;
  writeInternal(filePos - static_cast<int64_t>(bufferPos), buffer.data(), bufferPos);
  bufferPos = 0;
}

int64_t BufferedIndexOutput::getFilePointer() const { return filePos; }

int64_t BufferedIndexOutput::getChecksum() const {
  return static_cast<int64_t>(checksum_.getValue());
}

}  // namespace lucene::store
