#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "../IOException.hpp"

namespace lucene::store {

class DataInput {
 public:
  virtual ~DataInput() = default;

  virtual uint8_t readByte() = 0;
  virtual void readBytes(uint8_t* dst, size_t len) = 0;
  virtual std::shared_ptr<DataInput> clone() const = 0;

  int16_t readShort();
  int32_t readInt();
  int64_t readLong();
  int32_t readVInt();
  int64_t readVLong();
  int32_t readZInt();
  int64_t readZLong();
  std::string readString();

  /** Read a map of strings, as written by DataOutput::writeMapOfStrings. */
  std::map<std::string, std::string> readMapOfStrings();

  /** Read a set of strings, as written by DataOutput::writeSetOfStrings. */
  std::set<std::string> readSetOfStrings();

  virtual void skipBytes(size_t n);

  /** Read {@code count} longs into {@code dst[offset..offset+count-1]}. */
  void readLongs(int64_t* dst, int offset, int count);
};

}  // namespace lucene::store
