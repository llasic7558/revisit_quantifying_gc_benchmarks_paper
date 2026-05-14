#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.SegmentInfoFormat.
// Expert: controls the format of the SegmentInfo (segment metadata file).
// Read-side only: write method is deferred to Phase 4.

namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
}  // namespace lucene::index

namespace lucene::codecs {

class SegmentInfoFormat {
 public:
  virtual ~SegmentInfoFormat() = default;

  /**
   * Read SegmentInfo data from a directory.
   * @param directory  directory to read from (shared ownership so SegmentInfo can hold a ref)
   * @param segmentName name of the segment to read (e.g. "_0")
   * @param segmentID  expected identifier for the segment (16 bytes)
   * @param context    IOContext for opening files
   * @return populated SegmentInfo instance
   */
  virtual std::shared_ptr<lucene::index::SegmentInfo> read(
      std::shared_ptr<lucene::store::Directory> directory,
      const std::string& segmentName,
      const std::vector<uint8_t>& segmentID,
      const lucene::store::IOContext& context) = 0;
};

}  // namespace lucene::codecs
