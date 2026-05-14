#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/BytesStore.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// PHASE 2: Read side only.  Write API deferred to Phase 4.

#include "BytesReader.hpp"
#include "../../store/DataOutput.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace lucene::util::fst {

/**
 * Paged byte buffer used by FST for both write (build) and read (traverse).
 *
 * Internal storage: list of fixed-size blocks (power-of-two block size).
 * Read interface: getForwardReader() / getReverseReader().
 *
 * Phase 2 provides:
 *   - Constructor from blockBits (creates empty store, supports write API).
 *   - Read helpers: getByte(), getBytes()/copyBytes(), getPosition().
 *   - getForwardReader() and getReverseReader().
 *   - Write API (writeByte, writeBytes, etc.) — needed for FST construction
 *     during term dictionary loading.  Also implemented here for completeness
 *     even though Phase 4 was originally planned; it is straightforward and
 *     small.
 *
 * Java: BytesStore extends DataOutput implements Accountable.
 */
class BytesStore : public lucene::store::DataOutput {
 public:
  /** Create an empty BytesStore with the given block bits (blockSize = 1 << blockBits). */
  explicit BytesStore(int blockBits);

  // -----------------------------------------------------------------------
  // Write API
  // -----------------------------------------------------------------------

  void writeByte(uint8_t b) override;
  void writeBytes(const uint8_t* src, size_t len) override;

  /** Absolute write — dest must be < getPosition(). */
  void writeByte(int64_t dest, uint8_t b);

  /** Absolute write of len bytes — dest + len must be <= getPosition(). */
  void writeBytes(int64_t dest, const uint8_t* b, size_t len);

  /** Write 4 bytes (big-endian int) at absolute position. */
  void writeInt(int64_t pos, int32_t value);

  /** Copy bytes from a DataInput into this store (sequential write). */
  void copyBytes(lucene::store::DataInput& input, int64_t numBytes);

  /** Absolute copy within this store (src < dest, backwards copy). */
  void copyBytes(int64_t src, int64_t dest, int len);

  /** Reverse bytes from srcPos to destPos inclusive. */
  void reverse(int64_t srcPos, int64_t destPos);

  /** Advance write pointer by len bytes, allocating new blocks as needed. */
  void skipBytes(int len);

  /** Return current write position (total bytes written). */
  int64_t getPosition() const;

  /** Truncate to newLen bytes. newLen must be <= getPosition(). */
  void truncate(int64_t newLen);

  /** Finish: trim the last block to the exact number of bytes written. */
  void finish();

  /** Write all stored bytes to the given DataOutput. */
  void writeTo(lucene::store::DataOutput& out);

  int getBlockBits() const { return blockBits_; }

  // -----------------------------------------------------------------------
  // Read API
  // -----------------------------------------------------------------------

  /** Copy len bytes starting at absolute src position into dest array. */
  void copyBytes(int64_t src, uint8_t* dest, int offset, int len) const;

  // IMPORTANT: Reader holds a reference into BytesStore's block storage.
  // No writes may occur on this BytesStore while the returned reader is live,
  // otherwise reallocation may invalidate the reference.

  /** Return a forward-reading BytesReader starting at position 0. */
  std::unique_ptr<BytesReader> getForwardReader();

  /** Return a reverse-reading BytesReader. */
  std::unique_ptr<BytesReader> getReverseReader();

  /** Return a reverse-reading BytesReader; allowSingle controls single-block fast path. */
  std::unique_ptr<BytesReader> getReverseReader(bool allowSingle);

  std::string toString() const;

 private:
  std::vector<std::vector<uint8_t>> blocks_;
  int blockBits_;
  int blockSize_;
  int blockMask_;
  int nextWrite_;
};

}  // namespace lucene::util::fst
