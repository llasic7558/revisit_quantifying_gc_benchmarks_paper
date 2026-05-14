#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util {

class IntBlockPool {
 public:
  static constexpr int INT_BLOCK_SHIFT = 13;
  static constexpr int INT_BLOCK_SIZE = 1 << INT_BLOCK_SHIFT;
  static constexpr int INT_BLOCK_MASK = INT_BLOCK_SIZE - 1;

  class Allocator {
   public:
    virtual ~Allocator() = default;
    virtual std::vector<int32_t> getIntBlock() = 0;
    virtual void recycleIntBlocks(std::vector<std::vector<int32_t>>& blocks, int start,
                                   int end) = 0;
  };

  class DirectAllocator : public Allocator {
   public:
    std::vector<int32_t> getIntBlock() override {
      return std::vector<int32_t>(INT_BLOCK_SIZE, 0);
    }
    void recycleIntBlocks(std::vector<std::vector<int32_t>>&, int, int) override {}
  };

  explicit IntBlockPool(std::shared_ptr<Allocator> allocator);

  void nextBuffer();
  void append(int32_t v);
  int32_t read(size_t pos) const;

  /**
   * Reset the pool.
   * @param zeroFillBuffers if true, zero-fill retained buffers
   * @param reuseFirst      if true, keep the first buffer for reuse
   */
  void reset(bool zeroFillBuffers, bool reuseFirst);

  // -----------------------------------------------------------------------
  // Public fields (mirrors Java's package-visible fields)
  // -----------------------------------------------------------------------
  // All allocated int buffers — indexed by (intOffset / INT_BLOCK_SIZE).
  std::vector<std::vector<int32_t>> buffers;
  int32_t* buffer = nullptr;    ///< pointer into current int buffer
  int32_t  intUpto = INT_BLOCK_SIZE;   ///< write cursor within current buffer
  int64_t  intOffset = static_cast<int64_t>(-INT_BLOCK_SIZE); ///< absolute base of current buffer

  // -----------------------------------------------------------------------
  // Legacy accessors (kept for existing callers)
  // -----------------------------------------------------------------------
  std::vector<std::vector<int32_t>>& getBuffers() { return buffers; }
  int32_t* currentBuffer() { return buffer; }
  int getIntUpto() const { return intUpto; }
  int64_t getIntOffset() const { return intOffset; }

 private:
  std::shared_ptr<Allocator> allocator_;
  int bufferUpto_ = -1;
};

}  // namespace lucene::util
