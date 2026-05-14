#ifndef LUCENE_INDEX_MERGE_SCHEDULER_HPP
#define LUCENE_INDEX_MERGE_SCHEDULER_HPP

#include "MergePolicy.hpp"

namespace lucene::index {

// Forward declaration of IndexWriter
class IndexWriter;

/**
 * Expert: IndexWriter uses an instance implementing this interface to execute
 * the merges selected by a MergePolicy.
 *
 * Phase 7: Minimal abstract interface. In Phase 7, with NoMergePolicy,
 * merge() is never called (because findMerges always returns nullptr).
 */
class MergeScheduler {
 public:
  virtual ~MergeScheduler() = default;

  /**
   * Run the merges selected by the MergePolicy.
   *
   * In Phase 7, with NoMergePolicy, this is never called.
   *
   * @param writer the IndexWriter to merge on
   * @param trigger the MergeTrigger that caused this merge
   */
  virtual void merge(IndexWriter& writer, MergePolicy::MergeTrigger trigger) = 0;

  /**
   * Close this MergeScheduler.
   */
  virtual void close() {}
};

}  // namespace lucene::index

#endif  // LUCENE_INDEX_MERGE_SCHEDULER_HPP
