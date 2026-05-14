#pragma once

#include <memory>
#include <string>

#include "../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.FieldInfosFormat.
// Encodes/decodes FieldInfos.
// Read-side only: write method is deferred to Phase 4.

namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs {

class FieldInfosFormat {
 public:
  virtual ~FieldInfosFormat() = default;

  /** Read the FieldInfos previously written for this segment. */
  virtual std::shared_ptr<lucene::index::FieldInfos> read(
      lucene::store::Directory& directory,
      const lucene::index::SegmentInfo& segmentInfo,
      const std::string& segmentSuffix,
      const lucene::store::IOContext& iocontext) = 0;
};

}  // namespace lucene::codecs
