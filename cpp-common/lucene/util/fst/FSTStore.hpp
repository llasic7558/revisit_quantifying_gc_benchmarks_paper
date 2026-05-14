#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FSTStore.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "BytesReader.hpp"
#include "../../store/DataInput.hpp"
#include "../../store/DataOutput.hpp"

#include <cstdint>
#include <memory>

namespace lucene::util::fst {

/**
 * Abstraction for reading/writing bytes necessary for FST.
 *
 * Java: FSTStore interface.
 */
class FSTStore {
 public:
  virtual ~FSTStore() = default;

  /** Initialize this store by reading numBytes bytes from in. */
  virtual void init(lucene::store::DataInput& in, int64_t numBytes) = 0;

  /** Return the number of bytes stored. */
  virtual int64_t size() const = 0;

  /** Return a reverse-reading BytesReader. */
  virtual std::unique_ptr<BytesReader> getReverseBytesReader() = 0;

  /** Write all bytes to out (unsupported for OffHeapFSTStore). */
  virtual void writeTo(lucene::store::DataOutput& out) = 0;
};

}  // namespace lucene::util::fst
