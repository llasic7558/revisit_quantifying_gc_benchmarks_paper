#include "MonotonicBlockPackedReader.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>

#include "../../store/DataInput.hpp"
#include "DirectReader.hpp"

namespace lucene::util::packed {

// A DataInput backed by a fixed byte buffer — used to give DirectReader
// exactly the bytes for one block without over-reading into the next block's
// header bytes.
namespace {
class BoundedMemIn : public lucene::store::DataInput {
 public:
  explicit BoundedMemIn(std::vector<uint8_t> buf) : buf_(std::move(buf)) {}
  uint8_t readByte() override {
    if (pos_ >= buf_.size()) throw lucene::EOFException("BoundedMemIn EOF");
    return buf_[pos_++];
  }
  void readBytes(uint8_t* dst, size_t len) override {
    if (pos_ + len > buf_.size()) throw lucene::EOFException("BoundedMemIn EOF");
    std::memcpy(dst, buf_.data() + pos_, len);
    pos_ += len;
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<BoundedMemIn>(buf_);
    c->pos_ = pos_;
    return c;
  }

 private:
  std::vector<uint8_t> buf_;
  size_t pos_ = 0;
};
}  // namespace

MonotonicBlockPackedReader::MonotonicBlockPackedReader(lucene::store::DataInput* in,
                                                        int blockSize,
                                                        int64_t valueCount)
    : blockSize_(blockSize), valueCount_(valueCount) {
  int64_t remaining = valueCount;
  while (remaining > 0) {
    int n = static_cast<int>(std::min<int64_t>(blockSize, remaining));
    Block blk;
    blk.min = in->readZLong();
    int32_t avgBits = in->readInt();
    uint32_t u = static_cast<uint32_t>(avgBits);
    std::memcpy(&blk.avg, &u, sizeof(float));
    int bpv = in->readVInt();
    if (bpv == 0) {
      blk.values.assign(static_cast<size_t>(n), 0LL);
    } else {
      // Compute exact byte count written by DirectWriter for this block:
      // DirectWriter writes ceil(n * bpv / 8) bytes.
      int64_t totalBits = static_cast<int64_t>(n) * bpv;
      size_t byteCount = static_cast<size_t>((totalBits + 7) / 8);

      // Read exactly those bytes into a local buffer.
      std::vector<uint8_t> blockBytes(byteCount);
      in->readBytes(blockBytes.data(), byteCount);

      // Build a bounded DataInput over just these bytes.
      BoundedMemIn blockIn(std::move(blockBytes));

      // DirectReader::getInstance clones the input, so reading will be bounded.
      auto r = DirectReader::getInstance(&blockIn, bpv, 0);

      // maxRes = (2^bpv - 1) / 2  (the offset used by the writer)
      int64_t maxRes = (bpv == 64) ? static_cast<int64_t>(~0ULL >> 1)
                                   : ((1LL << bpv) - 1) / 2;
      blk.values.resize(static_cast<size_t>(n));
      for (int i = 0; i < n; i++) {
        blk.values[static_cast<size_t>(i)] = r->get(i) - maxRes;
      }
    }
    blocks_.push_back(std::move(blk));
    remaining -= n;
  }
}

int64_t MonotonicBlockPackedReader::get(int64_t index) const {
  int64_t blkIdx = index / blockSize_;
  int64_t off = index % blockSize_;
  const Block& b = blocks_[static_cast<size_t>(blkIdx)];
  int64_t expected = b.min + static_cast<int64_t>(b.avg * static_cast<float>(off));
  return expected + b.values[static_cast<size_t>(off)];
}

}  // namespace lucene::util::packed
