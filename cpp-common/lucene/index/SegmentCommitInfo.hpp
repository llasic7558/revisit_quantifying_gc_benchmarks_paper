#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "SegmentInfo.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.SegmentCommitInfo.
// Phase 2 Task 4: full read-side value type.
// Writer-side generation-advance helpers (advanceDelGen etc.) are omitted for now.

namespace lucene::index {

class SegmentCommitInfo {
 public:
  /** The SegmentInfo that we wrap. */
  std::shared_ptr<SegmentInfo> info;

  /**
   * @param info          SegmentInfo that we wrap
   * @param delCount      number of deleted documents
   * @param softDelCount  number of soft-deleted documents
   * @param delGen        deletion generation (-1 if no deletes)
   * @param fieldInfosGen FieldInfos generation (-1 if no updates)
   * @param docValuesGen  DocValues generation (-1 if no updates)
   * @param id            16-byte per-commit ID (may be null -> all-zero stored internally)
   */
  SegmentCommitInfo(std::shared_ptr<SegmentInfo> info,
                    int delCount,
                    int softDelCount,
                    int64_t delGen,
                    int64_t fieldInfosGen,
                    int64_t docValuesGen,
                    std::optional<std::array<uint8_t, 16>> id);

  // Accessors
  int getDelCount() const { return delCount_; }
  int getSoftDelCount() const { return softDelCount_; }
  int64_t getDelGen() const { return delGen_; }
  int64_t getFieldInfosGen() const { return fieldInfosGen_; }
  int64_t getDocValuesGen() const { return docValuesGen_; }

  bool hasDeletions() const { return delGen_ != -1; }
  bool hasFieldUpdates() const { return fieldInfosGen_ != -1; }

  const std::optional<std::array<uint8_t, 16>>& getId() const { return id_; }

  // FieldInfos update files
  const std::set<std::string>& getFieldInfosFiles() const { return fieldInfosFiles_; }
  void setFieldInfosFiles(const std::set<std::string>& files);

  // DocValues update files per field
  const std::map<int, std::set<std::string>>& getDocValuesUpdatesFiles() const {
    return dvUpdatesFiles_;
  }
  void setDocValuesUpdatesFiles(const std::map<int, std::set<std::string>>& dvFiles);

  /** Returns all files used by this segment commit. */
  std::set<std::string> files() const;

  std::string toString() const;
  std::string toString(int pendingDelCount) const;

 private:
  int delCount_;
  int softDelCount_;
  int64_t delGen_;
  int64_t fieldInfosGen_;
  int64_t docValuesGen_;
  std::optional<std::array<uint8_t, 16>> id_;

  std::set<std::string> fieldInfosFiles_;
  std::map<int, std::set<std::string>> dvUpdatesFiles_;
};

}  // namespace lucene::index
