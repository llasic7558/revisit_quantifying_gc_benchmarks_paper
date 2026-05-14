#pragma once

#include <cstdint>
#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.store.RandomAccessInput.
// Provides random-access positional reads into an IndexInput slice.
// Used by DirectReader and Lucene90NormsProducer for dense norm values.

namespace lucene::store {

class RandomAccessInput {
 public:
  virtual ~RandomAccessInput() = default;

  /** Read byte at absolute position pos. */
  virtual int8_t readByte(int64_t pos) = 0;

  /** Read 16-bit little-endian short at absolute position pos. */
  virtual int16_t readShort(int64_t pos) = 0;

  /** Read 32-bit little-endian int at absolute position pos. */
  virtual int32_t readInt(int64_t pos) = 0;

  /** Read 64-bit little-endian long at absolute position pos. */
  virtual int64_t readLong(int64_t pos) = 0;

  /** Length of the underlying slice in bytes. */
  virtual int64_t length() const = 0;
};

}  // namespace lucene::store
