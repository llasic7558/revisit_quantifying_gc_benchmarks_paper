#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace lucene::store {

class DataOutput {
 public:
  virtual ~DataOutput() = default;

  virtual void writeByte(uint8_t b) = 0;
  virtual void writeBytes(const uint8_t* src, size_t len) = 0;

  void writeShort(int16_t v);
  void writeInt(int32_t v);
  void writeLong(int64_t v);

  void writeVInt(int32_t v);
  void writeVLong(int64_t v);

  void writeZInt(int32_t v);
  void writeZLong(int64_t v);

  void writeString(std::string_view s);

  /** Write a map of strings; readable by DataInput::readMapOfStrings. */
  void writeMapOfStrings(const std::map<std::string, std::string>& map);

  /** Write a set of strings; readable by DataInput::readSetOfStrings. */
  void writeSetOfStrings(const std::set<std::string>& set);
};

}  // namespace lucene::store
