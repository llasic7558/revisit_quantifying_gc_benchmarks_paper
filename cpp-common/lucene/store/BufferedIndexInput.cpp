#include "BufferedIndexInput.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace lucene::store {

BufferedIndexInput::BufferedIndexInput(std::string resourceDesc, size_t bufferSize)
    : IndexInput(std::move(resourceDesc)), buffer(bufferSize) {}

uint8_t BufferedIndexInput::readByte() {
  if (bufferPos >= bufferLen) refill();
  return buffer[bufferPos++];
}

void BufferedIndexInput::readBytes(uint8_t* dst, size_t len) {
  size_t avail = bufferLen - bufferPos;
  if (len <= avail) {
    std::memcpy(dst, buffer.data() + bufferPos, len);
    bufferPos += len;
    return;
  }
  if (avail > 0) {
    std::memcpy(dst, buffer.data() + bufferPos, avail);
    dst += avail;
    len -= avail;
    bufferPos += avail;
  }

  if (len >= buffer.size()) {
    int64_t pos = bufferStart + static_cast<int64_t>(bufferPos);
    readInternal(pos, dst, len);
    bufferStart = pos + static_cast<int64_t>(len);
    bufferPos = 0;
    bufferLen = 0;
    return;
  }

  refill();
  if (bufferLen < len) throw EOFException("BufferedIndexInput.readBytes short read");
  std::memcpy(dst, buffer.data(), len);
  bufferPos = len;
}

int64_t BufferedIndexInput::getFilePointer() const {
  return bufferStart + static_cast<int64_t>(bufferPos);
}

void BufferedIndexInput::seek(int64_t pos) {
  if (pos >= bufferStart && pos < bufferStart + static_cast<int64_t>(bufferLen)) {
    bufferPos = static_cast<size_t>(pos - bufferStart);
  } else {
    bufferStart = pos;
    bufferPos = 0;
    bufferLen = 0;
  }
}

void BufferedIndexInput::refill() {
  int64_t start = bufferStart + static_cast<int64_t>(bufferPos);
  int64_t fileLen = length();
  int64_t remaining = fileLen - start;
  if (remaining <= 0) throw EOFException("BufferedIndexInput.refill past EOF");
  size_t toRead = std::min(buffer.size(), static_cast<size_t>(remaining));
  readInternal(start, buffer.data(), toRead);
  bufferStart = start;
  bufferPos = 0;
  bufferLen = toRead;
}

}  // namespace lucene::store
