#pragma once

#include <cstdint>
#include <memory>

namespace lucene::util::packed {

class PackedInts {
 public:
  static constexpr int VERSION_CURRENT = 2;

  class Reader {
   public:
    virtual ~Reader() = default;
    virtual int64_t get(int index) const = 0;
    virtual int size() const = 0;
    virtual int getBitsPerValue() const = 0;
  };

  class Mutable : public Reader {
   public:
    virtual void set(int index, int64_t value) = 0;
    virtual void clear() = 0;
  };

  static std::shared_ptr<Mutable> getMutable(int valueCount, int bitsPerValue);
  static int bitsRequired(int64_t maxValue);
  static int64_t maxValue(int bitsPerValue);
};

}  // namespace lucene::util::packed
