#include "IndexInput.hpp"

#include <stdexcept>
#include <memory>
#include <utility>

namespace lucene::store {

namespace {

/**
 * Default RandomAccessInput backed by a slice of an IndexInput.
 * Each positional read seeks to the given position and reads sequentially.
 * Not thread-safe (matches Java's contract: single-threaded per instance).
 */
class SliceRandomAccessInput final : public RandomAccessInput {
 public:
  SliceRandomAccessInput(std::shared_ptr<IndexInput> slice, int64_t length)
      : slice_(std::move(slice)), length_(length) {}

  int8_t readByte(int64_t pos) override {
    slice_->seek(pos);
    return static_cast<int8_t>(slice_->readByte());
  }

  int16_t readShort(int64_t pos) override {
    slice_->seek(pos);
    return slice_->readShort();
  }

  int32_t readInt(int64_t pos) override {
    slice_->seek(pos);
    return slice_->readInt();
  }

  int64_t readLong(int64_t pos) override {
    slice_->seek(pos);
    return slice_->readLong();
  }

  int64_t length() const override { return length_; }

 private:
  std::shared_ptr<IndexInput> slice_;
  int64_t length_;
};

}  // namespace

std::shared_ptr<RandomAccessInput> IndexInput::randomAccessSlice(
    int64_t offset, int64_t len) {
  auto s = slice("randomAccessSlice", offset, len);
  return std::make_shared<SliceRandomAccessInput>(std::move(s), len);
}

}  // namespace lucene::store
