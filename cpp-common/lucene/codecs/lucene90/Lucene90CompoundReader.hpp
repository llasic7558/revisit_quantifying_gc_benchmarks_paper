#pragma once

// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene90.Lucene90CompoundReader
// Phase 2 Task 7.

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <stdexcept>

#include "../../store/Directory.hpp"
#include "../../store/IOContext.hpp"

namespace lucene::store {
class IndexInput;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
}  // namespace lucene::index

namespace lucene::codecs::lucene90 {

/**
 * A read-only Directory that exposes each entry in a compound (.cfs/.cfe) file
 * as a sliced IndexInput.
 *
 * Compound segments are immutable; all write/mutate methods throw
 * UnsupportedOperationException.
 */
class Lucene90CompoundReader : public lucene::store::Directory {
 public:
  struct FileEntry {
    int64_t offset = 0;
    int64_t length = 0;
  };

  /**
   * Opens the .cfe (entries) and .cfs (data) files, validates headers, and
   * builds the entries map.
   */
  Lucene90CompoundReader(lucene::store::Directory& directory,
                         const lucene::index::SegmentInfo& si,
                         const lucene::store::IOContext& context);

  ~Lucene90CompoundReader() override;

  // ---------------------------------------------------------------------------
  // Directory read API
  // ---------------------------------------------------------------------------

  /** Returns the names of all virtual files in this compound segment. */
  std::vector<std::string> listAll() override;

  /** Returns the length of a virtual file. Throws if not found. */
  int64_t fileLength(const std::string& name) override;

  /**
   * Returns a sliced IndexInput over the .cfs data for the named virtual file.
   * @throws std::runtime_error if the file is not found.
   */
  std::shared_ptr<lucene::store::IndexInput> openInput(
      const std::string& name, const lucene::store::IOContext& ctx) override;

  void close() override;

  // ---------------------------------------------------------------------------
  // Unsupported (write) methods
  // ---------------------------------------------------------------------------

  void deleteFile(const std::string& name) override;

  std::shared_ptr<lucene::store::IndexOutput> createOutput(
      const std::string& name, const lucene::store::IOContext& ctx) override;

  std::shared_ptr<lucene::store::IndexOutput> createTempOutput(
      const std::string& prefix, const std::string& suffix,
      const lucene::store::IOContext& ctx) override;

  void sync(const std::set<std::string>& names) override;
  void syncMetaData() override;
  void rename(const std::string& source, const std::string& dest) override;

  std::shared_ptr<lucene::store::Lock> obtainLock(const std::string& name) override;

 private:
  // Read entries from the .cfe file; populates entries_.
  void readEntries(const uint8_t* segmentID, lucene::store::Directory& dir,
                   const std::string& entriesFileName);

  void ensureOpen() const;

  lucene::store::Directory& directory_;
  std::string segmentName_;
  // Keys are stripped segment-name prefixes (e.g. ".fnm"), matching Java.
  std::map<std::string, FileEntry> entries_;
  std::shared_ptr<lucene::store::IndexInput> handle_;  // .cfs file
  int version_ = 0;
  bool closed_ = false;
};

}  // namespace lucene::codecs::lucene90
