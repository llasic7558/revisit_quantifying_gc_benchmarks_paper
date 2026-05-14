#include "index/IndexFileDeleter.hpp"

#include "index/SegmentInfos.hpp"
#include "index/SegmentCommitInfo.hpp"
#include "store/Directory.hpp"

#include <algorithm>
#include <iostream>
#include <set>
#include <memory>
#include <utility>

namespace lucene::index {

IndexFileDeleter::IndexFileDeleter(std::shared_ptr<lucene::store::Directory> dir,
                                   std::shared_ptr<SegmentInfos> currentSegments)
    : directory_(std::move(dir)), currentSegments_(std::move(currentSegments)) {
  if (currentSegments_) {
    incRef(currentSegments_);
  }
}

void IndexFileDeleter::incRef(std::shared_ptr<SegmentInfos> sis) {
  if (!sis) return;

  // Collect files from all segments in SegmentInfos.
  std::vector<std::string> files;
  for (int i = 0; i < sis->size(); ++i) {
    auto sci = sis->info(i);
    if (sci) {
      auto segFiles = sci->files();
      for (const auto& f : segFiles) {
        files.push_back(f);
      }
    }
  }

  incRef(files);
}

void IndexFileDeleter::incRef(const std::vector<std::string>& files) {
  for (const auto& name : files) {
    ++refCounts_[name];
  }
}

void IndexFileDeleter::decRef(std::shared_ptr<SegmentInfos> sis) {
  if (!sis) return;

  // Collect files from all segments in SegmentInfos.
  std::vector<std::string> files;
  for (int i = 0; i < sis->size(); ++i) {
    auto sci = sis->info(i);
    if (sci) {
      auto segFiles = sci->files();
      for (const auto& f : segFiles) {
        files.push_back(f);
      }
    }
  }

  decRef(files);
}

void IndexFileDeleter::decRef(const std::vector<std::string>& files) {
  for (const auto& name : files) {
    auto it = refCounts_.find(name);
    if (it != refCounts_.end()) {
      --it->second;
      if (it->second <= 0) {
        deleteFile(name);
        refCounts_.erase(it);
      }
    }
  }
}

void IndexFileDeleter::checkpoint(std::shared_ptr<SegmentInfos> currentSegments) {
  // 1. incRef new segments
  if (currentSegments) {
    incRef(currentSegments);
  }

  // 2. decRef old segments
  if (currentSegments_) {
    decRef(currentSegments_);
  }

  // 3. Update current segments
  currentSegments_ = currentSegments;

  // 4. Delete any files in directory_ that aren't in refCounts_ AND match codec pattern
  if (!directory_) return;

  std::vector<std::string> allFiles = directory_->listAll();
  for (const auto& fileName : allFiles) {
    // Only delete codec files that have zero refcount
    if (isCodecFile(fileName) && refCounts_.count(fileName) == 0) {
      deleteFile(fileName);
    }
  }
}

void IndexFileDeleter::close() {
  // DecRef old files from current segments
  if (currentSegments_) {
    decRef(currentSegments_);
    currentSegments_ = nullptr;
  }
}

size_t IndexFileDeleter::getNumReferenced() const {
  return refCounts_.size();
}

void IndexFileDeleter::deleteFile(const std::string& fileName) {
  if (!directory_) return;

  try {
    directory_->deleteFile(fileName);
  } catch (const std::exception& e) {
    // Silently ignore deletion errors, matching Lucene behavior
    (void)e;  // Avoid unused variable warning
  }
}

bool IndexFileDeleter::isCodecFile(const std::string& fileName) {
  // Match patterns: _N.*, segments*, pending_segments*
  if (fileName.empty()) return false;

  if (fileName[0] == '_') {
    // Segment files like _0.si, _0.fnm, etc.
    return true;
  }

  if (fileName.find("segments") == 0) {
    // segments, segments_N, segments.gen, etc.
    return true;
  }

  if (fileName.find("pending_segments") == 0) {
    // pending_segments_N, etc.
    return true;
  }

  return false;
}

}  // namespace lucene::index
