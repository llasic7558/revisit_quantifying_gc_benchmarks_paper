#include "DirectReader.hpp"

#include "../../IOException.hpp"
#include <memory>
#include <utility>

namespace lucene::util::packed {

namespace {

// LazyDirectReader: stores a clone of the input positioned at the start of the
// packed data, and decodes values on demand by seeking (re-cloning from base).
// This avoids over-reading and is compatible with MemIn implementations that
// don't throw EOFException.
class LazyDirectReader : public PackedInts::Reader {
 public:
  LazyDirectReader(std::shared_ptr<lucene::store::DataInput> base, int bpv,
                   int64_t offsetValues, int64_t valueCount)
      : base_(std::move(base)), bpv_(bpv), offset_(offsetValues),
        valueCount_(valueCount) {}

  int64_t get(int index) const override {
    if (bpv_ == 64) {
      // Each value is exactly 8 bytes. Skip to the byte and read directly.
      int64_t byteOff = (offset_ + index) * 8LL;
      auto in = base_->clone();
      in->skipBytes(static_cast<size_t>(byteOff));
      uint64_t v = 0;
      for (int i = 0; i < 8; i++) v = (v << 8) | in->readByte();
      return static_cast<int64_t>(v);
    }

    int64_t bitStart = (offset_ + index) * static_cast<int64_t>(bpv_);
    int64_t byteStart = bitStart >> 3;
    int bitOffset = static_cast<int>(bitStart & 7);

    // Accumulate enough bytes (ceil((bitOffset + bpv) / 8) bytes) from byteStart.
    int bytesNeeded = (bitOffset + bpv_ + 7) / 8;

    auto in = base_->clone();
    in->skipBytes(static_cast<size_t>(byteStart));

    // Accumulate big-endian into a 64-bit window (max bpv=56 fits in 8 bytes
    // with up to 7 bits of offset, so we need at most (7+56+7)/8 = 8 bytes).
    uint64_t acc = 0;
    for (int i = 0; i < bytesNeeded; i++) acc = (acc << 8) | in->readByte();

    // The bits we want are at position (bytesNeeded*8 - bitOffset - bpv) from the LSB.
    int shift = bytesNeeded * 8 - bitOffset - bpv_;
    uint64_t mask = (1ULL << bpv_) - 1;
    return static_cast<int64_t>((acc >> shift) & mask);
  }

  int size() const override { return static_cast<int>(valueCount_); }
  int getBitsPerValue() const override { return bpv_; }

 private:
  std::shared_ptr<lucene::store::DataInput> base_;
  int bpv_;
  int64_t offset_;
  int64_t valueCount_;
};

}  // namespace

std::shared_ptr<PackedInts::Reader> DirectReader::getInstance(
    lucene::store::DataInput* in, int bitsPerValue, int64_t offset) {
  // Clone the input so LazyDirectReader owns its own positioned copy.
  auto cloned = in->clone();
  // valueCount is unknown from this API; set to max — callers use get(index)
  // with known bounds.
  int64_t valueCount = INT64_MAX / bitsPerValue;
  return std::make_shared<LazyDirectReader>(std::move(cloned), bitsPerValue, offset,
                                             valueCount);
}

}  // namespace lucene::util::packed
