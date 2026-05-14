#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.SegmentWriteState.
// POD holder for common parameters used during segment write.
//
// Phase 4 Task 4.

#include <memory>
#include <string>
#include <utility>

#include "../store/Directory.hpp"
#include "../store/IOContext.hpp"

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs {

struct SegmentWriteState {
  /** Directory where this segment will be written to. */
  std::shared_ptr<lucene::store::Directory> directory;

  /** SegmentInfo describing this segment. */
  std::shared_ptr<lucene::index::SegmentInfo> segmentInfo;

  /** FieldInfos describing all fields in this segment. */
  std::shared_ptr<lucene::index::FieldInfos> fieldInfos;

  /** IOContext for all writes. */
  lucene::store::IOContext context;

  /**
   * Unique suffix for any postings files written for this segment.
   * PerFieldPostingsFormat sets this for each wrapped format.
   */
  std::string segmentSuffix;

  /** Create a SegmentWriteState (4 args, suffix defaults to empty). */
  SegmentWriteState(std::shared_ptr<lucene::store::Directory> dir,
                    std::shared_ptr<lucene::index::SegmentInfo> info,
                    std::shared_ptr<lucene::index::FieldInfos> fieldInfos,
                    lucene::store::IOContext context)
      : directory(std::move(dir)),
        segmentInfo(std::move(info)),
        fieldInfos(std::move(fieldInfos)),
        context(std::move(context)),
        segmentSuffix("") {}

  /** Create a SegmentWriteState (5 args, explicit suffix). */
  SegmentWriteState(std::shared_ptr<lucene::store::Directory> dir,
                    std::shared_ptr<lucene::index::SegmentInfo> info,
                    std::shared_ptr<lucene::index::FieldInfos> fieldInfos,
                    lucene::store::IOContext context,
                    std::string segmentSuffix)
      : directory(std::move(dir)),
        segmentInfo(std::move(info)),
        fieldInfos(std::move(fieldInfos)),
        context(std::move(context)),
        segmentSuffix(std::move(segmentSuffix)) {}

  /** Create a shallow copy with a new segment suffix. */
  SegmentWriteState(const SegmentWriteState& other, std::string newSegmentSuffix)
      : directory(other.directory),
        segmentInfo(other.segmentInfo),
        fieldInfos(other.fieldInfos),
        context(other.context),
        segmentSuffix(std::move(newSegmentSuffix)) {}
};

}  // namespace lucene::codecs
