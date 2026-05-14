#include "SegmentInfo.hpp"

#include <algorithm>
#include <regex>
#include <memory>
#include <optional>
#include <utility>

#include "../IOException.hpp"
#include "IndexFileNames.hpp"

namespace lucene::index {

SegmentInfo::SegmentInfo(std::shared_ptr<lucene::store::Directory> dir,
                         Version version,
                         Version minVersion,
                         std::string name,
                         int maxDoc,
                         bool isCompoundFile,
                         std::shared_ptr<lucene::codecs::Codec> codec,
                         std::map<std::string, std::string> diagnostics,
                         std::array<uint8_t, 16> id,
                         std::map<std::string, std::string> attributes)
    : dir_(std::move(dir)),
      name_(std::move(name)),
      maxDoc_(maxDoc),
      isCompoundFile_(isCompoundFile),
      codec_(std::move(codec)),
      diagnostics_(std::move(diagnostics)),
      id_(id),
      attributes_(std::move(attributes)),
      version_(version),
      minVersion_(minVersion) {}

SegmentInfo::SegmentInfo(std::shared_ptr<lucene::store::Directory> dir,
                         Version version,
                         std::optional<Version> minVersion,
                         std::string name,
                         int maxDoc,
                         bool isCompoundFile,
                         std::shared_ptr<lucene::codecs::Codec> codec,
                         std::map<std::string, std::string> diagnostics,
                         std::array<uint8_t, 16> id,
                         std::map<std::string, std::string> attributes)
    : dir_(std::move(dir)),
      name_(std::move(name)),
      maxDoc_(maxDoc),
      isCompoundFile_(isCompoundFile),
      codec_(std::move(codec)),
      diagnostics_(std::move(diagnostics)),
      id_(id),
      attributes_(std::move(attributes)),
      version_(version),
      minVersion_(std::move(minVersion)) {}

int SegmentInfo::maxDoc() const {
  if (maxDoc_ == -1) {
    throw lucene::IllegalStateException("maxDoc isn't set yet");
  }
  return maxDoc_;
}

void SegmentInfo::setMaxDoc(int maxDoc) {
  if (maxDoc_ != -1) {
    throw lucene::IllegalStateException(
        "maxDoc was already set: this.maxDoc=" + std::to_string(maxDoc_) +
        " vs maxDoc=" + std::to_string(maxDoc));
  }
  maxDoc_ = maxDoc;
}

void SegmentInfo::setCodec(std::shared_ptr<lucene::codecs::Codec> codec) {
  codec_ = std::move(codec);
}

void SegmentInfo::setDiagnostics(std::map<std::string, std::string> diagnostics) {
  diagnostics_ = std::move(diagnostics);
}

void SegmentInfo::addDiagnostics(const std::map<std::string, std::string>& diagnostics) {
  for (const auto& [k, v] : diagnostics) {
    diagnostics_[k] = v;
  }
}

std::string SegmentInfo::getAttribute(const std::string& key) const {
  auto it = attributes_.find(key);
  return (it != attributes_.end()) ? it->second : std::string{};
}

std::string SegmentInfo::putAttribute(const std::string& key, const std::string& value) {
  std::string old;
  auto it = attributes_.find(key);
  if (it != attributes_.end()) {
    old = it->second;
    it->second = value;
  } else {
    attributes_[key] = value;
  }
  return old;
}

const std::set<std::string>& SegmentInfo::files() const {
  if (!setFiles_.has_value()) {
    throw lucene::IllegalStateException(
        "files were not computed yet; segment=" + name_ + " maxDoc=" + std::to_string(maxDoc_));
  }
  return setFiles_.value();
}

void SegmentInfo::setFiles(const std::set<std::string>& files) {
  setFiles_ = std::set<std::string>{};
  addFiles(files);
}

void SegmentInfo::addFiles(const std::set<std::string>& files) {
  checkFileNames(files);
  for (const auto& f : files) {
    setFiles_.value().insert(namedForThisSegment(f));
  }
}

void SegmentInfo::addFile(const std::string& file) {
  checkFileNames({file});
  setFiles_.value().insert(namedForThisSegment(file));
}

std::string SegmentInfo::namedForThisSegment(const std::string& file) const {
  return name_ + IndexFileNames::stripSegmentName(file);
}

void SegmentInfo::checkFileNames(const std::set<std::string>& files) const {
  // Validate names match the codec file pattern: _<segment>[_<suffix>].<ext>
  // or compound-file-like names. We use a lightweight check.
  // Allow both lowercase and uppercase in segment suffixes (PerFieldPostingsFormat
  // uses suffixes like "Lucene90_0", which contains uppercase letters).
  static const std::regex CODEC_FILE_PATTERN("_[a-zA-Z0-9]+(_[a-zA-Z0-9]+)*\\..*",
                                              std::regex::optimize);
  for (const auto& file : files) {
    if (!std::regex_match(file, CODEC_FILE_PATTERN)) {
      throw lucene::IllegalArgumentException(
          "invalid codec filename '" + file + "'");
    }
    // Check for .tmp extension (case-insensitive)
    if (file.size() >= 4) {
      std::string ext = file.substr(file.size() - 4);
      std::transform(ext.begin(), ext.end(), ext.begin(),
                     [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (ext == ".tmp") {
        throw lucene::IllegalArgumentException(
            "invalid codec filename '" + file + "', cannot end with .tmp extension");
      }
    }
  }
}

std::string SegmentInfo::toString() const {
  return toString(0);
}

std::string SegmentInfo::toString(int delCount) const {
  std::string s;
  s += name_ + "(" + version_.toString() + "):";
  s += (isCompoundFile_ ? 'c' : 'C');
  s += std::to_string(maxDoc_);
  if (delCount != 0) {
    s += "/" + std::to_string(delCount);
  }
  if (!diagnostics_.empty()) {
    s += ":[diagnostics=" + std::to_string(static_cast<int>(diagnostics_.size())) + " entries]";
  }
  return s;
}

}  // namespace lucene::index
