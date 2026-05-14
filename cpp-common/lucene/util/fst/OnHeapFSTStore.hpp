#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/OnHeapFSTStore.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "FSTStore.hpp"
#include "BytesStore.hpp"
#include "ReverseBytesReader.hpp"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

namespace lucene::util::fst {

/**
 * On-heap storage for FST bytes.
 *
 * For small FSTs (numBytes <= 1 << maxBlockBits) a plain byte[] is used.
 * For larger FSTs a BytesStore with paged blocks is used.
 *
 * Java: OnHeapFSTStore implements FSTStore.
 */
class OnHeapFSTStore final : public FSTStore {
 public:
  /** maxBlockBits: 1..30. Blocks of size 1 << maxBlockBits. */
  explicit OnHeapFSTStore(int maxBlockBits) : maxBlockBits_(maxBlockBits) {
    if (maxBlockBits < 1 || maxBlockBits > 30) {
      throw std::invalid_argument(
          "maxBlockBits should be 1 .. 30; got " + std::to_string(maxBlockBits));
    }
  }

  void init(lucene::store::DataInput& in, int64_t numBytes) override {
    int64_t threshold = static_cast<int64_t>(1) << maxBlockBits_;
    if (numBytes > threshold) {
      // Large FST: use paged BytesStore.
      bytes_ = std::make_unique<BytesStore>(maxBlockBits_);
      bytes_->copyBytes(in, numBytes);
    } else {
      // Small FST: read into a single contiguous byte[].
      bytesArray_.resize(static_cast<size_t>(numBytes));
      in.readBytes(bytesArray_.data(), static_cast<size_t>(numBytes));
    }
  }

  int64_t size() const override {
    if (!bytesArray_.empty()) {
      return static_cast<int64_t>(bytesArray_.size());
    } else {
      return bytes_ ? bytes_->getPosition() : 0;
    }
  }

  std::unique_ptr<BytesReader> getReverseBytesReader() override {
    if (!bytesArray_.empty()) {
      return std::make_unique<ReverseBytesReader>(bytesArray_);
    } else {
      return bytes_->getReverseReader();
    }
  }

  void writeTo(lucene::store::DataOutput& out) override {
    if (bytes_) {
      bytes_->writeTo(out);
    } else {
      out.writeBytes(bytesArray_.data(), bytesArray_.size());
    }
  }

 private:
  int maxBlockBits_;
  std::unique_ptr<BytesStore> bytes_;
  std::vector<uint8_t> bytesArray_;
};

}  // namespace lucene::util::fst
