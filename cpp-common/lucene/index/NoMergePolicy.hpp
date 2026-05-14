#ifndef LUCENE_INDEX_NO_MERGE_POLICY_HPP
#define LUCENE_INDEX_NO_MERGE_POLICY_HPP

#include "MergePolicy.hpp"
#include <memory>

namespace lucene::index {

/**
 * A MergePolicy which never returns merges to execute.
 * Use it if you want to prevent segment merges (as in DaCapo benchmarks).
 *
 * Singleton pattern: all calls use NoMergePolicy::INSTANCE().
 */
class NoMergePolicy : public MergePolicy {
 public:
  /** Get the singleton instance. */
  static std::shared_ptr<NoMergePolicy> INSTANCE();

  /**
   * Always returns nullptr (no merges).
   *
   * @param trigger the event that triggered the merge
   * @param infos the total set of segments in the index
   * @param writer the IndexWriter
   * @return nullptr (no merges ever returned by NoMergePolicy)
   */
  std::shared_ptr<MergeSpecification> findMerges(
      MergeTrigger trigger,
      std::shared_ptr<SegmentInfos> infos,
      IndexWriter& writer) override;

  /**
   * Always returns nullptr (no forced merges).
   *
   * @param infos the total set of segments in the index
   * @param maxSegmentCount ignored
   * @param writer the IndexWriter
   * @return nullptr
   */
  std::shared_ptr<MergeSpecification> findForcedMerges(
      std::shared_ptr<SegmentInfos> infos,
      int32_t maxSegmentCount,
      IndexWriter& writer) override;

  /**
   * Always returns nullptr (no delete merges).
   *
   * @param infos the total set of segments in the index
   * @param writer the IndexWriter
   * @return nullptr
   */
  std::shared_ptr<MergeSpecification> findForcedDeletesMerges(
      std::shared_ptr<SegmentInfos> infos,
      IndexWriter& writer) override;

 private:
  NoMergePolicy() = default;
  static std::shared_ptr<NoMergePolicy> instance_;
};

}  // namespace lucene::index

#endif  // LUCENE_INDEX_NO_MERGE_POLICY_HPP
