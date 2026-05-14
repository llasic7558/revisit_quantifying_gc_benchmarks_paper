#include "BufferedChecksumIndexInput.hpp"
#include <memory>
#include <utility>

namespace lucene::store {

BufferedChecksumIndexInput::BufferedChecksumIndexInput(std::shared_ptr<IndexInput> main)
    : ChecksumIndexInput(main->getName()), main_(std::move(main)) {}

uint8_t BufferedChecksumIndexInput::readByte() {
  uint8_t b = main_->readByte();
  checksum_.update(b);
  return b;
}

void BufferedChecksumIndexInput::readBytes(uint8_t* dst, size_t len) {
  main_->readBytes(dst, len);
  checksum_.update(dst, len);
}

int64_t BufferedChecksumIndexInput::getFilePointer() const {
  return main_->getFilePointer();
}

int64_t BufferedChecksumIndexInput::length() const { return main_->length(); }

int64_t BufferedChecksumIndexInput::getChecksum() const {
  return static_cast<int64_t>(checksum_.getValue());
}

std::shared_ptr<DataInput> BufferedChecksumIndexInput::clone() const {
  throw lucene::UnsupportedOperationException(
      "BufferedChecksumIndexInput.clone not supported");
}

void BufferedChecksumIndexInput::close() { main_->close(); }

}  // namespace lucene::store
