#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.SegmentInfo.
// Phase 2 Task 4: full implementation.
// Deferred: indexSort (Sort class not needed for DaCapo).

namespace lucene::store {
class Directory;
}

namespace lucene::codecs {
class Codec;
}

namespace lucene::index {

class SegmentInfo {
 public:
  static constexpr int NO = -1;
  static constexpr int YES = 1;

  // Version stored as "major.minor.bugfix" string (e.g. "9.7.0").
  struct Version {
    int major = 0;
    int minor = 0;
    int bugfix = 0;

    std::string toString() const {
      return std::to_string(major) + "." + std::to_string(minor) + "." +
             std::to_string(bugfix);
    }

    bool onOrAfter(const Version& other) const {
      if (major != other.major) return major > other.major;
      if (minor != other.minor) return minor > other.minor;
      return bugfix >= other.bugfix;
    }
  };

  SegmentInfo(std::shared_ptr<lucene::store::Directory> dir,
              Version version,
              Version minVersion,
              std::string name,
              int maxDoc,
              bool isCompoundFile,
              std::shared_ptr<lucene::codecs::Codec> codec,
              std::map<std::string, std::string> diagnostics,
              std::array<uint8_t, 16> id,
              std::map<std::string, std::string> attributes
              // TODO(Phase 2 Task 5+): Sort indexSort deferred
              );

  // Overload accepting nullable minVersion (used by Lucene90SegmentInfoFormat::read).
  SegmentInfo(std::shared_ptr<lucene::store::Directory> dir,
              Version version,
              std::optional<Version> minVersion,
              std::string name,
              int maxDoc,
              bool isCompoundFile,
              std::shared_ptr<lucene::codecs::Codec> codec,
              std::map<std::string, std::string> diagnostics,
              std::array<uint8_t, 16> id,
              std::map<std::string, std::string> attributes);

  // Accessors
  const std::string& getName() const { return name_; }
  int maxDoc() const;
  bool getUseCompoundFile() const { return isCompoundFile_; }
  void setUseCompoundFile(bool v) { isCompoundFile_ = v; }

  std::shared_ptr<lucene::codecs::Codec> getCodec() const { return codec_; }
  void setCodec(std::shared_ptr<lucene::codecs::Codec> codec);

  const std::array<uint8_t, 16>& getId() const { return id_; }
  const std::shared_ptr<lucene::store::Directory>& dir() const { return dir_; }

  const std::map<std::string, std::string>& getDiagnostics() const { return diagnostics_; }
  void setDiagnostics(std::map<std::string, std::string> diagnostics);
  void addDiagnostics(const std::map<std::string, std::string>& diagnostics);

  std::string getAttribute(const std::string& key) const;
  std::string putAttribute(const std::string& key, const std::string& value);
  const std::map<std::string, std::string>& getAttributes() const { return attributes_; }

  const Version& getVersion() const { return version_; }
  const std::optional<Version>& getMinVersion() const { return minVersion_; }

  // File set management
  const std::set<std::string>& files() const;
  void setFiles(const std::set<std::string>& files);
  void addFile(const std::string& file);
  void addFiles(const std::set<std::string>& files);

  /** Strips any segment name from the file, renaming it with this segment's name. */
  std::string namedForThisSegment(const std::string& file) const;

  std::string toString() const;
  std::string toString(int delCount) const;

  // Package-level: setMaxDoc (only call once)
  void setMaxDoc(int maxDoc);

 private:
  std::shared_ptr<lucene::store::Directory> dir_;
  std::string name_;
  int maxDoc_;
  bool isCompoundFile_;
  std::shared_ptr<lucene::codecs::Codec> codec_;
  std::map<std::string, std::string> diagnostics_;
  std::array<uint8_t, 16> id_;
  std::map<std::string, std::string> attributes_;
  Version version_;
  std::optional<Version> minVersion_;

  std::optional<std::set<std::string>> setFiles_;

  void checkFileNames(const std::set<std::string>& files) const;
};

}  // namespace lucene::index
