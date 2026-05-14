#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.store.ByteArrayDataInput.
// A DataInput backed by a plain byte array (non-owning view + length).
// Used by SegmentTermsEnumFrame to parse in-memory block data.
//
// Phase 2 Task 18.

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

#include "DataInput.hpp"

namespace lucene::store {

/**
 * DataInput backed by a flat byte array.
 *
 * Does NOT own the underlying bytes — the caller must ensure the array
 * outlives any reads.  Use reset() to re-point to a new buffer.
 *
 * Java: org.apache.lucene.store.ByteArrayDataInput
 */
class ByteArrayDataInput final : public DataInput {
 public:
  ByteArrayDataInput() = default;

  /** Construct positioned at the start of bytes[0 .. length). */
  ByteArrayDataInput(const uint8_t* bytes, int offset, int length)
      : bytes_(bytes), pos_(offset), limit_(offset + length), origin_(offset) {}

  // -------------------------------------------------------------------------
  // Lifecycle
  // -------------------------------------------------------------------------

  /** Reset to a new byte array slice. */
  void reset(const uint8_t* bytes, int offset, int length) {
    bytes_  = bytes;
    pos_    = offset;
    limit_  = offset + length;
    origin_ = offset;
  }

  /** Rewind to the beginning of the last reset() slice. */
  void rewind() { pos_ = origin_; }

  // -------------------------------------------------------------------------
  // Position
  // -------------------------------------------------------------------------

  /** Current read position (absolute byte index within the underlying array). */
  int getPosition() const { return pos_; }

  /** True if all bytes have been consumed. */
  bool eof() const { return pos_ == limit_; }

  // -------------------------------------------------------------------------
  // DataInput interface
  // -------------------------------------------------------------------------

  uint8_t readByte() override {
    if (pos_ >= limit_) throw std::out_of_range("ByteArrayDataInput: read past EOF");
    return bytes_[pos_++];
  }

  void readBytes(uint8_t* dst, size_t len) override {
    if (pos_ + static_cast<int>(len) > limit_)
      throw std::out_of_range("ByteArrayDataInput: readBytes past EOF");
    std::memcpy(dst, bytes_ + pos_, len);
    pos_ += static_cast<int>(len);
  }

  void skipBytes(size_t n) override {
    int newPos = pos_ + static_cast<int>(n);
    if (newPos > limit_)
      throw std::out_of_range("ByteArrayDataInput: skipBytes past EOF");
    pos_ = newPos;
  }

  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<ByteArrayDataInput>();
    c->bytes_  = bytes_;
    c->pos_    = pos_;
    c->limit_  = limit_;
    c->origin_ = origin_;
    return c;
  }

 private:
  const uint8_t* bytes_{nullptr};
  int pos_{0};
  int limit_{0};
  int origin_{0};
};

}  // namespace lucene::store
