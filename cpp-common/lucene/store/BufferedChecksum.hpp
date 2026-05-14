#pragma once

#include <cstddef>
#include <cstdint>

namespace lucene::store {

// Matches Java's java.util.zip.CRC32 byte-for-byte.
// Wraps zlib's crc32_z — same polynomial (0xEDB88320, IEEE 802.3).
class BufferedChecksum {
 public:
  BufferedChecksum();

  void update(uint8_t b);
  void update(const uint8_t* buf, size_t len);
  uint32_t getValue() const;
  void reset();

 private:
  uint32_t value_;
};

}  // namespace lucene::store
