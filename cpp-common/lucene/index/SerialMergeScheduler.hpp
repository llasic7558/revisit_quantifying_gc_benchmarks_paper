#ifndef LUCENE_INDEX_SERIAL_MERGE_SCHEDULER_HPP
#define LUCENE_INDEX_SERIAL_MERGE_SCHEDULER_HPP

#include "MergeScheduler.hpp"
#include "MergePolicy.hpp"

namespace lucene::index {

/**
 * A MergeScheduler that performs merges sequentially using the current thread.
 *
 * Phase 7: In combination with NoMergePolicy, merge() is never called
 * (because NoMergePolicy::findMerges always returns nullptr).
 */
class SerialMergeScheduler : public MergeScheduler {
 public:
  /**
   * Run merges sequentially (no-op in Phase 7 with NoMergePolicy).
   *
   * @param writer the IndexWriter
   * @param trigger the MergeTrigger
   */
  void merge(IndexWriter& writer, MergePolicy::MergeTrigger trigger) override;

  /**
   * Close this scheduler.
   */
  void close() override;
};

}  // namespace lucene::index

#endif  // LUCENE_INDEX_SERIAL_MERGE_SCHEDULER_HPP
