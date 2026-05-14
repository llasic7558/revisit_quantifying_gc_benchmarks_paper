// Ported from Lucene 9.7.0 MultiLevelSkipListWriter.java (Phase 4 Task 5)
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../store/DataOutput.hpp"

// Forward declarations
namespace lucene::store {
class IndexOutput;
}  // namespace lucene::store

namespace lucene::codecs {

/**
 * Abstract base class for writing multi-level skip lists.
 *
 * Mirrors org.apache.lucene.codecs.MultiLevelSkipListWriter.
 *
 * Subclasses must implement writeSkipData(level, skipBuffer) which writes the
 * actual per-level skip data into a per-level in-memory buffer. writeSkip()
 * flushes all level buffers to the real IndexOutput in top-down order.
 *
 * @lucene.experimental
 */
class MultiLevelSkipListWriter {
 public:
  virtual ~MultiLevelSkipListWriter() = default;

  /**
   * Writes the current skip data to the per-level in-memory buffers.
   * The current document frequency df determines the max level that skip
   * data is written to.
   *
   * @param df the current document frequency (must be a multiple of skipInterval)
   */
  void bufferSkip(int32_t df);

  /**
   * Writes all buffered skip levels to output.
   *
   * @param output the IndexOutput the skip lists shall be written to
   * @return the file pointer of the skip list start
   */
  int64_t writeSkip(lucene::store::IndexOutput& output);

 protected:
  /** Number of skip levels active for this term. */
  int32_t numberOfSkipLevels_;

  MultiLevelSkipListWriter(int32_t skipInterval,
                           int32_t skipMultiplier,
                           int32_t maxSkipLevels,
                           int32_t df);

  MultiLevelSkipListWriter(int32_t skipInterval,
                           int32_t maxSkipLevels,
                           int32_t df);

  /** Allocates per-level skip buffers. */
  void init();

  /** Creates new buffers or empties existing ones. Overridable by subclasses. */
  virtual void resetSkip();

  /**
   * Subclasses encode the actual skip data here.
   *
   * @param level      the level skip data shall be written for
   * @param skipBuffer the per-level in-memory buffer to write to
   */
  virtual void writeSkipData(int32_t level,
                             lucene::store::DataOutput& skipBuffer) = 0;

  /**
   * Writes the length of a level to the final output (as a vlong).
   * Overridable for subclasses that want a different encoding.
   */
  virtual void writeLevelLength(int64_t levelLength,
                                lucene::store::IndexOutput& output);

  /**
   * Writes a child pointer into a per-level buffer (as a vlong).
   * Overridable for subclasses that want a different encoding.
   */
  virtual void writeChildPointer(int64_t childPointer,
                                 lucene::store::DataOutput& skipBuffer);

  // ---------------------------------------------------------------------------
  // LevelBuffer — a resettable in-memory byte buffer that implements DataOutput.
  // Mirrors Java's ByteBuffersDataOutput (newResettableInstance).
  // Defined in the header so unique_ptr<LevelBuffer> destructs correctly.
  // ---------------------------------------------------------------------------
  struct LevelBuffer : public lucene::store::DataOutput {
    std::vector<uint8_t> buf;

    void writeByte(uint8_t b) override { buf.push_back(b); }
    void writeBytes(const uint8_t* src, size_t len) override {
      buf.insert(buf.end(), src, src + len);
    }
    void reset() { buf.clear(); }
    int64_t size() const { return static_cast<int64_t>(buf.size()); }
    void copyTo(lucene::store::DataOutput& out) {
      if (!buf.empty()) out.writeBytes(buf.data(), buf.size());
    }
  };

 private:
  int32_t skipInterval_;
  int32_t skipMultiplier_;

  // Per-level in-memory byte buffers (one per level).
  std::vector<std::unique_ptr<LevelBuffer>> skipBuffer_;

  /** MathUtil::log — 1 + floor(log_base(x)). */
  static int32_t log(int32_t x, int32_t base);
};

}  // namespace lucene::codecs
