#pragma once

#include <memory>
#include <string>
#include <utility>

#include "../store/Directory.hpp"
#include "../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.SegmentReadState.
// POD holder for common parameters used during segment read.

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs {

struct SegmentReadState {
  /** Directory where this segment is read from. */
  std::shared_ptr<lucene::store::Directory> directory;

  /** SegmentInfo describing this segment. */
  std::shared_ptr<lucene::index::SegmentInfo> segmentInfo;

  /** FieldInfos describing all fields in this segment. */
  std::shared_ptr<lucene::index::FieldInfos> fieldInfos;

  /** IOContext to pass to Directory::openInput. */
  lucene::store::IOContext context;

  /**
   * Unique suffix for any postings files read for this segment.
   * PerFieldPostingsFormat sets this for each wrapped format.
   */
  std::string segmentSuffix;

  /** Create a SegmentReadState (4 args, suffix defaults to empty). */
  SegmentReadState(std::shared_ptr<lucene::store::Directory> dir,
                   std::shared_ptr<lucene::index::SegmentInfo> info,
                   std::shared_ptr<lucene::index::FieldInfos> fieldInfos,
                   lucene::store::IOContext context)
      : directory(std::move(dir)),
        segmentInfo(std::move(info)),
        fieldInfos(std::move(fieldInfos)),
        context(std::move(context)),
        segmentSuffix("") {}

  /** Create a SegmentReadState (5 args, explicit suffix). */
  SegmentReadState(std::shared_ptr<lucene::store::Directory> dir,
                   std::shared_ptr<lucene::index::SegmentInfo> info,
                   std::shared_ptr<lucene::index::FieldInfos> fieldInfos,
                   lucene::store::IOContext context,
                   std::string segmentSuffix)
      : directory(std::move(dir)),
        segmentInfo(std::move(info)),
        fieldInfos(std::move(fieldInfos)),
        context(std::move(context)),
        segmentSuffix(std::move(segmentSuffix)) {}

  /** Create a SegmentReadState from another with a new suffix. */
  SegmentReadState(const SegmentReadState& other, std::string newSegmentSuffix)
      : directory(other.directory),
        segmentInfo(other.segmentInfo),
        fieldInfos(other.fieldInfos),
        context(other.context),
        segmentSuffix(std::move(newSegmentSuffix)) {}
};

}  // namespace lucene::codecs
