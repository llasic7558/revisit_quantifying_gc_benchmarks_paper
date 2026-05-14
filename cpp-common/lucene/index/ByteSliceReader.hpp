#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include "../store/DataInput.hpp"
#include "../util/ByteBlockPool.hpp"

namespace lucene::index {

/**
 * DataInput that reads from the slice-linked posting byte streams written by
 * TermsHashPerField::writeByte / writeVInt.
 *
 * A posting stream is a sequence of slices in the ByteBlockPool.  Each slice
 * has a fixed capacity determined by its level; the last few bytes hold a
 * little-endian forwarding address to the next slice.
 *
 * Direct port of org.apache.lucene.index.ByteSliceReader (Lucene 9.7.0).
 */
class ByteSliceReader : public lucene::store::DataInput {
 public:
  ByteSliceReader() = default;

  /**
   * Initialise the reader to traverse stream [startIndex, endIndex).
   *
   * @param pool        the ByteBlockPool that owns the slice data
   * @param startIndex  absolute pool address of the first byte of the stream
   * @param endIndex    absolute pool address one past the last byte of the stream
   *                    (i.e. the value stored in termStreamAddressBuffer)
   */
  void init(const lucene::util::ByteBlockPool& pool,
            int32_t startIndex,
            int32_t endIndex);

  /** True iff all bytes have been consumed. */
  bool eof() const;

  // -----------------------------------------------------------------------
  // DataInput overrides
  // -----------------------------------------------------------------------
  uint8_t readByte() override;
  void readBytes(uint8_t* dst, size_t len) override;
  std::shared_ptr<lucene::store::DataInput> clone() const override;
  void skipBytes(size_t numBytes) override;

 private:
  const lucene::util::ByteBlockPool* pool_ = nullptr;

  int32_t bufferUpto_   = 0;
  int32_t bufferOffset_ = 0;
  const uint8_t* buffer_ = nullptr;
  int32_t upto_         = 0;
  int32_t limit_        = 0;
  int32_t level_        = 0;
  int32_t endIndex_     = 0;

  void nextSlice();
};

}  // namespace lucene::index
