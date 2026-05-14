#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../../store/DataInput.hpp"
#include "PackedInts.hpp"

namespace lucene::util::packed {

class DirectReader {
 public:
  static std::shared_ptr<PackedInts::Reader> getInstance(lucene::store::DataInput* in,
                                                          int bitsPerValue,
                                                          int64_t offset);
};

}  // namespace lucene::util::packed
