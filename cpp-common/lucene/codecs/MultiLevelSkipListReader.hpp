// Ported from Lucene 9.7.0 MultiLevelSkipListReader.java (Phase 2 Task 13)
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../store/IndexInput.hpp"

namespace lucene::codecs {

/**
 * Abstract base class for reading multi-level skip lists.
 *
 * Subclasses must implement readSkipData(level, skipStream) which defines
 * the actual on-disk skip data format.
 */
class MultiLevelSkipListReader {
 public:
  virtual ~MultiLevelSkipListReader() = default;

  /** Returns doc id to which the last skipTo() has skipped. */
  int getDoc() const { return lastDoc_; }

  /**
   * Skips entries to the first beyond the current whose document number
   * is >= target. Returns the current doc count.
   */
  virtual int skipTo(int target);

  /** Initializes the reader for reuse on a new term. */
  void init(int64_t skipPointer, int df);

  /** Close non-base skip streams. */
  void close();

 protected:
  int maxNumberOfSkipLevels_;
  int numberOfSkipLevels_;

  /** Doc id of current skip entry per level. */
  std::vector<int> skipDoc_;

  MultiLevelSkipListReader(std::shared_ptr<lucene::store::IndexInput> skipStream,
                           int maxSkipLevels,
                           int skipInterval,
                           int skipMultiplier);

  MultiLevelSkipListReader(std::shared_ptr<lucene::store::IndexInput> skipStream,
                           int maxSkipLevels,
                           int skipInterval);

  /**
   * Subclasses implement the actual skip data format.
   * Returns the doc delta read from the stream.
   */
  virtual int readSkipData(int level, lucene::store::IndexInput& skipStream) = 0;

  /** Read the level length (vlong). */
  virtual int64_t readLevelLength(lucene::store::IndexInput& skipStream);

  /** Read the child pointer (vlong). */
  virtual int64_t readChildPointer(lucene::store::IndexInput& skipStream);

  /** Seek the given level to lastChildPointer. */
  virtual void seekChild(int level);

  /** Copies values of the last read skip entry at this level. */
  virtual void setLastSkipData(int level);

 private:
  int docCount_;

  // Per-level skipStream handles. skipStream_[0] is the base (owned externally).
  // Higher levels are clones created in loadSkipLevels().
  std::vector<std::shared_ptr<lucene::store::IndexInput>> skipStream_;

  // Start pointer (file offset) of each skip level.
  std::vector<int64_t> skipPointer_;

  // Skip interval for each level.
  std::vector<int> skipInterval_;

  // Number of docs skipped per level (cumulative).
  std::vector<int> numSkipped_;

  // Child pointer of current skip entry per level.
  std::vector<int64_t> childPointer_;

  // Doc id of last read skip entry with docId <= target.
  int lastDoc_;

  // childPointer of last read skip entry with docId <= target.
  int64_t lastChildPointer_;

  int skipMultiplier_;

  bool loadNextSkip(int level);
  void loadSkipLevels();

  /** MathUtil::log(x, base) — compute ceil(log_base(x)). */
  static int log(int x, int base);
};

}  // namespace lucene::codecs
