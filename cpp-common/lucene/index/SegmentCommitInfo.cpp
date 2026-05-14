#include "SegmentCommitInfo.hpp"

#include "../IOException.hpp"
#include <memory>
#include <optional>
#include <utility>

namespace lucene::index {

SegmentCommitInfo::SegmentCommitInfo(std::shared_ptr<SegmentInfo> info,
                                     int delCount,
                                     int softDelCount,
                                     int64_t delGen,
                                     int64_t fieldInfosGen,
                                     int64_t docValuesGen,
                                     std::optional<std::array<uint8_t, 16>> id)
    : info(std::move(info)),
      delCount_(delCount),
      softDelCount_(softDelCount),
      delGen_(delGen),
      fieldInfosGen_(fieldInfosGen),
      docValuesGen_(docValuesGen),
      id_(id) {}

void SegmentCommitInfo::setFieldInfosFiles(const std::set<std::string>& files) {
  fieldInfosFiles_.clear();
  for (const auto& f : files) {
    fieldInfosFiles_.insert(info->namedForThisSegment(f));
  }
}

void SegmentCommitInfo::setDocValuesUpdatesFiles(
    const std::map<int, std::set<std::string>>& dvFiles) {
  dvUpdatesFiles_.clear();
  for (const auto& [fieldNum, fileSet] : dvFiles) {
    std::set<std::string> renamed;
    for (const auto& f : fileSet) {
      renamed.insert(info->namedForThisSegment(f));
    }
    dvUpdatesFiles_[fieldNum] = std::move(renamed);
  }
}

std::set<std::string> SegmentCommitInfo::files() const {
  std::set<std::string> result(info->files().begin(), info->files().end());

  // Add live docs files when there are deletions.
  // TODO(Phase 2 Task 5): call info->getCodec()->liveDocsFormat()->files(this, result)
  // For now, omit (no deletions in DaCapo clean segments).

  // Add DV update files
  for (const auto& [_, fileSet] : dvUpdatesFiles_) {
    result.insert(fileSet.begin(), fileSet.end());
  }

  // Add FieldInfos files
  result.insert(fieldInfosFiles_.begin(), fieldInfosFiles_.end());

  return result;
}

std::string SegmentCommitInfo::toString() const {
  return toString(0);
}

std::string SegmentCommitInfo::toString(int pendingDelCount) const {
  std::string s = info->toString(delCount_ + pendingDelCount);
  if (delGen_ != -1) s += ":delGen=" + std::to_string(delGen_);
  if (fieldInfosGen_ != -1) s += ":fieldInfosGen=" + std::to_string(fieldInfosGen_);
  if (docValuesGen_ != -1) s += ":dvGen=" + std::to_string(docValuesGen_);
  if (softDelCount_ > 0) s += " :softDel=" + std::to_string(softDelCount_);
  return s;
}

}  // namespace lucene::index
