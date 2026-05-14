#pragma once

#include <memory>

#include "../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.CompoundFormat.
// Encodes/decodes compound files.
// Read-side only: write method is deferred to Phase 4.

namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
}  // namespace lucene::index

namespace lucene::codecs {

class CompoundFormat {
 public:
  virtual ~CompoundFormat() = default;

  /**
   * Returns a Directory view (read-only) for the compound files in this segment.
   */
  virtual std::shared_ptr<lucene::store::Directory> getCompoundReader(
      lucene::store::Directory& dir,
      const lucene::index::SegmentInfo& si,
      const lucene::store::IOContext& context) = 0;
};

}  // namespace lucene::codecs
