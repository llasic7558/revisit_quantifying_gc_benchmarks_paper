#include "BufferedChecksum.hpp"

#include <zlib.h>

namespace lucene::store {

BufferedChecksum::BufferedChecksum() : value_(0) {}

void BufferedChecksum::update(uint8_t b) {
  value_ = static_cast<uint32_t>(::crc32_z(value_, &b, 1));
}

void BufferedChecksum::update(const uint8_t* buf, size_t len) {
  value_ = static_cast<uint32_t>(::crc32_z(value_, buf, len));
}

uint32_t BufferedChecksum::getValue() const { return value_; }

void BufferedChecksum::reset() { value_ = 0; }

}  // namespace lucene::store
