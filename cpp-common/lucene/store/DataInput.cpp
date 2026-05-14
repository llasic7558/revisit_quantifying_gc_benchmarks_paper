#include "DataInput.hpp"

#include <array>
#include <algorithm>
#include <cstdint>
#include <vector>
#include <utility>

namespace lucene::store {

// Lucene 9.x uses little-endian byte order for fixed-width values
// (same as Java DataInput.readShort/readInt/readLong which read LSB-first).

int16_t DataInput::readShort() {
  uint8_t b1 = readByte();
  uint8_t b2 = readByte();
  return static_cast<int16_t>((static_cast<uint16_t>(b2) << 8) | b1);
}

int32_t DataInput::readInt() {
  uint8_t b1 = readByte();
  uint8_t b2 = readByte();
  uint8_t b3 = readByte();
  uint8_t b4 = readByte();
  return (static_cast<int32_t>(b4) << 24) | (static_cast<int32_t>(b3) << 16) |
         (static_cast<int32_t>(b2) << 8) | static_cast<int32_t>(b1);
}

int64_t DataInput::readLong() {
  int64_t lo = static_cast<uint32_t>(readInt());
  int64_t hi = static_cast<uint32_t>(readInt());
  return (hi << 32) | lo;
}

int32_t DataInput::readVInt() {
  uint32_t result = 0;
  int shift = 0;
  for (int i = 0; i < 5; i++) {
    uint8_t b = readByte();
    result |= static_cast<uint32_t>(b & 0x7F) << shift;
    if ((b & 0x80) == 0) return static_cast<int32_t>(result);
    shift += 7;
  }
  throw IOException("readVInt: invalid encoding (>5 bytes)");
}

int64_t DataInput::readVLong() {
  uint64_t result = 0;
  int shift = 0;
  for (int i = 0; i < 10; i++) {
    uint8_t b = readByte();
    result |= static_cast<uint64_t>(b & 0x7F) << shift;
    if ((b & 0x80) == 0) return static_cast<int64_t>(result);
    shift += 7;
  }
  throw IOException("readVLong: invalid encoding (>10 bytes)");
}

int32_t DataInput::readZInt() {
  uint32_t z = static_cast<uint32_t>(readVInt());
  return static_cast<int32_t>((z >> 1) ^ -static_cast<int32_t>(z & 1));
}

int64_t DataInput::readZLong() {
  uint64_t z = static_cast<uint64_t>(readVLong());
  return static_cast<int64_t>((z >> 1) ^ -static_cast<int64_t>(z & 1));
}

std::string DataInput::readString() {
  int32_t len = readVInt();
  if (len < 0) throw IOException("readString: negative length");
  std::string s(len, '\0');
  if (len > 0) readBytes(reinterpret_cast<uint8_t*>(s.data()), len);
  return s;
}

std::map<std::string, std::string> DataInput::readMapOfStrings() {
  int count = readVInt();
  if (count < 0) throw IOException("readMapOfStrings: negative count");
  std::map<std::string, std::string> map;
  for (int i = 0; i < count; i++) {
    std::string key = readString();
    std::string value = readString();
    map.emplace(std::move(key), std::move(value));
  }
  return map;
}

std::set<std::string> DataInput::readSetOfStrings() {
  int count = readVInt();
  if (count < 0) throw IOException("readSetOfStrings: negative count");
  std::set<std::string> s;
  for (int i = 0; i < count; i++) {
    s.insert(readString());
  }
  return s;
}

void DataInput::readLongs(int64_t* dst, int offset, int count) {
  for (int i = 0; i < count; ++i) {
    dst[offset + i] = readLong();
  }
}

void DataInput::skipBytes(size_t n) {
  std::array<uint8_t, 1024> scratch{};
  while (n > 0) {
    size_t chunk = std::min(n, scratch.size());
    readBytes(scratch.data(), chunk);
    n -= chunk;
  }
}

}  // namespace lucene::store
