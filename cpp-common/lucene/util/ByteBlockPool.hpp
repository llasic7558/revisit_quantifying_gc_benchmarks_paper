#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util {

class ByteBlockPool {
 public:
  static constexpr int BYTE_BLOCK_SHIFT = 15;
  static constexpr int BYTE_BLOCK_SIZE = 1 << BYTE_BLOCK_SHIFT;
  static constexpr int BYTE_BLOCK_MASK = BYTE_BLOCK_SIZE - 1;

  // Slice level tables — mirrors Java ByteBlockPool.
  // LEVEL_SIZE_ARRAY[level] = number of bytes in a slice at that level
  // (last 4 bytes are a forward pointer to the next slice).
  // NEXT_LEVEL_ARRAY[level] = which level the slice grows to when full.
  // FIRST_LEVEL_SIZE = LEVEL_SIZE_ARRAY[0] = 5 bytes.
  static constexpr int FIRST_LEVEL_SIZE = 5;
  static const int LEVEL_SIZE_ARRAY[10];
  static const int NEXT_LEVEL_ARRAY[10];

  class Allocator {
   public:
    virtual ~Allocator() = default;
    virtual std::vector<uint8_t> getByteBlock() = 0;
    virtual void recycleByteBlocks(std::vector<std::vector<uint8_t>>& blocks, int start,
                                    int end) = 0;
  };

  class DirectAllocator : public Allocator {
   public:
    std::vector<uint8_t> getByteBlock() override {
      return std::vector<uint8_t>(BYTE_BLOCK_SIZE, 0);
    }
    void recycleByteBlocks(std::vector<std::vector<uint8_t>>&, int, int) override {}
  };

  explicit ByteBlockPool(std::shared_ptr<Allocator> allocator);

  void nextBuffer();

  void append(uint8_t b);
  void appendBytes(const uint8_t* src, size_t len);

  uint8_t read(size_t pos) const;

  /**
   * Reset the pool.
   * @param zeroFillBuffers if true, zero-fill retained buffers
   * @param reuseFirst      if true, keep the first buffer for reuse
   */
  void reset(bool zeroFillBuffers, bool reuseFirst);

  // -----------------------------------------------------------------------
  // Slice-writer API (used by TermsHashPerField and ByteSliceReader)
  // -----------------------------------------------------------------------

  /**
   * Allocate a new slice of the given size at the current pool position.
   * Returns the absolute byte address (offset into the global address space,
   * i.e. byteOffset + byteUpto before the slice was written).
   * The last byte of the slice is set to the end-of-slice sentinel for level 0.
   */
  int32_t newSlice(int32_t size);

  /**
   * Called when a write hits the end-of-slice sentinel byte.
   * Allocates the next slice (at the next level), writes the forwarding address
   * (4 bytes little-endian) at `bytes[offset]`, and returns the offset within
   * the CURRENT buffer (i.e. byteUpto - 1 after allocation).
   *
   * On return, `buffer` and `byteOffset` reflect the new allocation position.
   *
   * @param slice  the buffer containing the full slice
   * @param upto   offset within `slice` pointing at the end-of-slice sentinel
   * @return       new write offset within `buffer`
   */
  int32_t allocSlice(uint8_t* slice, int32_t upto);

  /**
   * Like allocSlice, but for the writeBytes fast path.
   * Returns a packed int32: high 24 bits = new offset, low 8 bits = slice size.
   */
  int32_t allocKnownSizeSlice(uint8_t* slice, int32_t upto);

  // -----------------------------------------------------------------------
  // Public fields (match Java's package-visible fields for TermsHashPerField)
  // -----------------------------------------------------------------------

  // Pointer to the most recently allocated buffer (valid after nextBuffer()).
  uint8_t* buffer = nullptr;
  int32_t byteUpto = BYTE_BLOCK_SIZE;  // write cursor within current buffer
  int64_t byteOffset = static_cast<int64_t>(-BYTE_BLOCK_SIZE);  // absolute base of current buffer

  // All allocated buffers (random access by buffer index).
  std::vector<std::vector<uint8_t>> buffers;

  // -----------------------------------------------------------------------
  // Legacy accessor API (keep for existing callers)
  // -----------------------------------------------------------------------
  std::vector<std::vector<uint8_t>>& getBuffers() { return buffers; }
  uint8_t* currentBuffer() { return buffer; }
  int getByteUpto() const { return byteUpto; }
  int64_t getByteOffset() const { return byteOffset; }

 private:
  std::shared_ptr<Allocator> allocator_;
  // bufferUpto_ = index of current buffer in buffers[]
  int bufferUpto_ = -1;
};

}  // namespace lucene::util
