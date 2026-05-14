#ifndef LUCENE_INDEX_MERGE_POLICY_HPP
#define LUCENE_INDEX_MERGE_POLICY_HPP

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::index {

// Forward declarations
class SegmentInfos;
class IndexWriter;

/**
 * Expert: a MergePolicy determines the sequence of primitive merge operations.
 *
 * Whenever the segments in an index have been altered by IndexWriter, either the
 * addition of a newly flushed segment, addition of many segments from addIndexes* calls, or a
 * previous merge that may now need to cascade, IndexWriter invokes findMerges to
 * give the MergePolicy a chance to pick merges that are now required.
 *
 * Phase 7 Implementation: Minimal abstract interface for NoMergePolicy integration.
 * Full merge infrastructure (OneMergeProgress, complete merge machinery) not needed.
 */
class MergePolicy {
 public:
  /** Trigger indicating why a merge was invoked. */
  enum class MergeTrigger {
    EXPLICIT,      // forceMerge() was called
    SEGMENT_FLUSH, // segment was just flushed
    FULL_FLUSH,    // commit/getReader triggered a full flush
  };

  /**
   * Phase 7 stub: OneMerge encapsulates a single merge operation.
   * We only include empty stub; full implementation not needed for NoMergePolicy.
   */
  struct OneMerge {};

  /**
   * Phase 7 stub: MergeSpecification contains a list of merges to be performed.
   * For NoMergePolicy, always null; for Phase 8+ full merging, this would be populated.
   */
  struct MergeSpecification {
    std::vector<std::shared_ptr<OneMerge>> merges;
  };

  virtual ~MergePolicy() = default;

  /**
   * Determine what set of merge operations are now necessary on the index.
   * IndexWriter calls this whenever there is a change to the segments.
   *
   * @param trigger the event that triggered the merge
   * @param infos the total set of segments in the index
   * @param writer the IndexWriter to find merges on
   * @return nullptr if no merges are necessary, otherwise a MergeSpecification
   */
  virtual std::shared_ptr<MergeSpecification> findMerges(
      MergeTrigger trigger,
      std::shared_ptr<SegmentInfos> infos,
      IndexWriter& writer) = 0;

  /**
   * Determine what set of merge operations is necessary in order to merge to
   * <= the specified segment count.
   *
   * Phase 7: Stubbed to return nullptr.
   *
   * @param infos the total set of segments in the index
   * @param maxSegmentCount requested maximum number of segments
   * @param writer the IndexWriter
   * @return nullptr (no forced merges in Phase 7)
   */
  virtual std::shared_ptr<MergeSpecification> findForcedMerges(
      std::shared_ptr<SegmentInfos> infos,
      int32_t maxSegmentCount,
      IndexWriter& writer) {
    return nullptr;
  }

  /**
   * Determine what set of merge operations is necessary in order to expunge all deletes.
   *
   * Phase 7: Stubbed to return nullptr.
   *
   * @param infos the total set of segments in the index
   * @param writer the IndexWriter
   * @return nullptr (no delete merges in Phase 7)
   */
  virtual std::shared_ptr<MergeSpecification> findForcedDeletesMerges(
      std::shared_ptr<SegmentInfos> infos,
      IndexWriter& writer) {
    return nullptr;
  }
};

}  // namespace lucene::index

#endif  // LUCENE_INDEX_MERGE_POLICY_HPP
