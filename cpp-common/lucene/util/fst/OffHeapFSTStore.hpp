#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/OffHeapFSTStore.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// NOTE: Java OffHeapFSTStore requires an IndexInput with randomAccessSlice().
// Phase 2 does not have a RandomAccessInput layer yet.  This stub stores the
// bytes on-heap (identical behaviour to OnHeapFSTStore) so that callers that
// pass an OffHeapFSTStore still work correctly.  The only missing feature is
// the zero-copy mmap path — immaterial for correctness.
//
// TODO(Phase 3+): wire a real RandomAccessInput once MMapDirectory is ported.

#include "FSTStore.hpp"
#include "BytesStore.hpp"
#include "ReverseBytesReader.hpp"
#include "../../IOException.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util::fst {

/**
 * Off-heap FST store stub.
 *
 * Currently backed by an on-heap byte[] (same as OnHeapFSTStore).
 * writeTo() throws UnsupportedOperationException to match Java semantics.
 */
class OffHeapFSTStore final : public FSTStore {
 public:
  OffHeapFSTStore() = default;

  void init(lucene::store::DataInput& in, int64_t numBytes) override {
    numBytes_ = numBytes;
    bytesArray_.resize(static_cast<size_t>(numBytes));
    in.readBytes(bytesArray_.data(), static_cast<size_t>(numBytes));
  }

  int64_t size() const override { return numBytes_; }

  std::unique_ptr<BytesReader> getReverseBytesReader() override {
    return std::make_unique<ReverseBytesReader>(bytesArray_);
  }

  void writeTo(lucene::store::DataOutput& /*out*/) override {
    throw lucene::UnsupportedOperationException(
        "writeTo is not supported for OffHeapFSTStore");
  }

 private:
  int64_t numBytes_{0};
  std::vector<uint8_t> bytesArray_;
};

}  // namespace lucene::util::fst
