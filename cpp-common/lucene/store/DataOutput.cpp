#include "DataOutput.hpp"

namespace lucene::store {

// Lucene 9.x uses little-endian byte order for fixed-width values
// (same as Java DataOutput which writes LSB-first for writeShort/writeInt/writeLong).

void DataOutput::writeShort(int16_t v) {
  writeByte(static_cast<uint8_t>(v & 0xFF));
  writeByte(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void DataOutput::writeInt(int32_t v) {
  writeByte(static_cast<uint8_t>(v & 0xFF));
  writeByte(static_cast<uint8_t>((v >> 8) & 0xFF));
  writeByte(static_cast<uint8_t>((v >> 16) & 0xFF));
  writeByte(static_cast<uint8_t>((v >> 24) & 0xFF));
}

void DataOutput::writeLong(int64_t v) {
  writeInt(static_cast<int32_t>(v & 0xFFFFFFFFLL));
  writeInt(static_cast<int32_t>(v >> 32));
}

void DataOutput::writeVInt(int32_t v) {
  uint32_t u = static_cast<uint32_t>(v);
  while ((u & ~0x7FU) != 0) {
    writeByte(static_cast<uint8_t>((u & 0x7FU) | 0x80U));
    u >>= 7;
  }
  writeByte(static_cast<uint8_t>(u));
}

void DataOutput::writeVLong(int64_t v) {
  uint64_t u = static_cast<uint64_t>(v);
  while ((u & ~0x7FULL) != 0) {
    writeByte(static_cast<uint8_t>((u & 0x7FULL) | 0x80ULL));
    u >>= 7;
  }
  writeByte(static_cast<uint8_t>(u));
}

void DataOutput::writeZInt(int32_t v) {
  uint32_t z = (static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31);
  writeVInt(static_cast<int32_t>(z));
}

void DataOutput::writeZLong(int64_t v) {
  uint64_t z = (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63);
  writeVLong(static_cast<int64_t>(z));
}

void DataOutput::writeString(std::string_view s) {
  writeVInt(static_cast<int32_t>(s.size()));
  if (!s.empty()) {
    writeBytes(reinterpret_cast<const uint8_t*>(s.data()), s.size());
  }
}

void DataOutput::writeMapOfStrings(const std::map<std::string, std::string>& map) {
  writeVInt(static_cast<int32_t>(map.size()));
  for (const auto& [k, v] : map) {
    writeString(k);
    writeString(v);
  }
}

void DataOutput::writeSetOfStrings(const std::set<std::string>& set) {
  writeVInt(static_cast<int32_t>(set.size()));
  for (const auto& s : set) {
    writeString(s);
  }
}

}  // namespace lucene::store
