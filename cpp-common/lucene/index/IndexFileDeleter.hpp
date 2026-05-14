#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace lucene::store {
class Directory;
}

namespace lucene::index {

class SegmentInfos;

// Simplified Phase 7 version:
// - Refcount-based file tracking only
// - No IndexCommit history; just current segments
// - No Policy indirection
// - Deletes happen synchronously on checkpoint()
//
// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexFileDeleter,
// but much simplified: keeps only current commit, no policy, no multi-commit tracking.
class IndexFileDeleter {
 public:
  explicit IndexFileDeleter(std::shared_ptr<lucene::store::Directory> dir,
                            std::shared_ptr<SegmentInfos> currentSegments);

  // Increment refcounts for all files in SegmentInfos.
  void incRef(std::shared_ptr<SegmentInfos> sis);

  // Increment refcounts for explicit file list.
  void incRef(const std::vector<std::string>& files);

  // Decrement refcounts; refcount-zero files are pending-delete.
  void decRef(std::shared_ptr<SegmentInfos> sis);

  // Decrement refcounts for explicit file list.
  void decRef(const std::vector<std::string>& files);

  // After successful commit:
  //  1. incRef(newSegments)
  //  2. decRef(currentSegments_)
  //  3. set currentSegments_ = newSegments
  //  4. Delete any files in directory_ that aren't in refCounts_ AND match the
  //     codec naming pattern.
  void checkpoint(std::shared_ptr<SegmentInfos> currentSegments);

  void close();

  size_t getNumReferenced() const;

 private:
  std::shared_ptr<lucene::store::Directory> directory_;
  std::unordered_map<std::string, int32_t> refCounts_;
  std::shared_ptr<SegmentInfos> currentSegments_;

  // Delete a file, ignoring errors.
  void deleteFile(const std::string& fileName);

  // Check if a filename matches Lucene codec patterns:
  // - starts with "_" (segment files: _0.si, _0.fnm, etc.)
  // - starts with "segments" (segments_N or segments)
  // - starts with "pending_segments" (pending_segments_N)
  static bool isCodecFile(const std::string& fileName);
};

}  // namespace lucene::index
