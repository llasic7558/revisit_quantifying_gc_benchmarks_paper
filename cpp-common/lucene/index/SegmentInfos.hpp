#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <functional>
#include <utility>

#include "SegmentCommitInfo.hpp"
// SegmentInfo.hpp included transitively via SegmentCommitInfo.hpp

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.SegmentInfos.
// Phase 2 Task 4: value type + read/write.
//
// Format constants (segments_N file):
//   VERSION_70  = 7   (added indexCreatedVersionMajor)
//   VERSION_72  = 8   (counter changed to VLong)
//   VERSION_74  = 9   (added softDelCount)
//   VERSION_86  = 10  (added SegmentCommitInfo IDs)
//   VERSION_CURRENT = VERSION_86 = 10

namespace lucene::store {
class Directory;
class ChecksumIndexInput;
class DataInput;
class IndexOutput;
}  // namespace lucene::store

namespace lucene::codecs {
class Codec;
}

namespace lucene::index {

class SegmentInfos {
 public:
  // Lucene segments_N format version constants.
  static constexpr int VERSION_70 = 7;
  static constexpr int VERSION_72 = 8;
  static constexpr int VERSION_74 = 9;
  static constexpr int VERSION_86 = 10;
  static constexpr int VERSION_CURRENT = VERSION_86;

  /** Lucene version that wrote this commit. Stored as "major.minor.bugfix". */
  std::string luceneVersion;

  /** Version of the oldest segment, or empty if no segments. */
  std::string minSegmentLuceneVersion;

  /** Monotonic version counter: increments on every commit. */
  int64_t version = 0;

  /** Counter used to generate new segment names (_0, _1, ...). */
  int64_t counter = 0;

  /** Opaque user data attached at commit time. */
  std::map<std::string, std::string> userData;

  /** The list of segments in this commit. */
  std::vector<std::shared_ptr<SegmentCommitInfo>> segments;

  /** 16-byte per-commit identifier. */
  std::array<uint8_t, 16> id{};

  /** Lucene index-created major version. */
  int indexCreatedVersionMajor = 9;

  // ---- Constructors ----

  /** Construct a new SegmentInfos (write side). */
  explicit SegmentInfos(int indexCreatedVersionMajor = 9);

  // ---- Accessors ----

  int size() const { return static_cast<int>(segments.size()); }
  void add(std::shared_ptr<SegmentCommitInfo> sci) { segments.push_back(std::move(sci)); }
  std::shared_ptr<SegmentCommitInfo> info(int i) const { return segments[i]; }

  int64_t getGeneration() const { return generation_; }
  int64_t getLastGeneration() const { return lastGeneration_; }
  std::string getSegmentsFileName() const;

  // ---- Static helpers ----

  /** Find the highest generation among files that look like segments_N. */
  static int64_t getLastCommitGeneration(const std::vector<std::string>& files);
  static std::string getLastCommitSegmentsFileName(const std::vector<std::string>& files);
  static int64_t generationFromSegmentsFileName(const std::string& fileName);

  // ---- Read ----

  /**
   * Read from a Directory by opening the named segments_N file.
   * codecResolver: callback to look up Codec by name.
   *   Signature: std::shared_ptr<Codec> (const std::string& name)
   *   May return nullptr — callers are responsible for null-codec SegmentInfos.
   *   TODO(Phase 2 Task 5): wire in real codec registry.
   */
  using CodecResolver = std::function<std::shared_ptr<lucene::codecs::Codec>(const std::string&)>;

  static std::shared_ptr<SegmentInfos> readCommit(
      std::shared_ptr<lucene::store::Directory> directory,
      const std::string& segmentFileName,
      CodecResolver codecResolver = nullptr);

  /** Read from an already-opened ChecksumIndexInput (generation extracted from filename). */
  static std::shared_ptr<SegmentInfos> readCommit(
      std::shared_ptr<lucene::store::Directory> directory,
      std::shared_ptr<lucene::store::ChecksumIndexInput> input,
      int64_t generation,
      CodecResolver codecResolver = nullptr);

  /** Find and read the latest commit in the directory. */
  static std::shared_ptr<SegmentInfos> readLatestCommit(
      std::shared_ptr<lucene::store::Directory> directory,
      CodecResolver codecResolver = nullptr);

  // ---- Write ----

  /** Write this SegmentInfos to the given IndexOutput. */
  void write(lucene::store::IndexOutput& out) const;

  /**
   * Write to a pending_segments_N file in the directory, then call finaliseCommit.
   * For test/Phase 4 use; full commit machinery (sync, rename) is not implemented here.
   */
  void write(std::shared_ptr<lucene::store::Directory> directory);

 private:
  int64_t generation_ = -1;
  int64_t lastGeneration_ = -1;

  static void parseSegmentInfos(std::shared_ptr<lucene::store::Directory> directory,
                                 lucene::store::DataInput& input,
                                 SegmentInfos& infos,
                                 int format,
                                 CodecResolver codecResolver);
};

}  // namespace lucene::index
