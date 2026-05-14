#include "Lucene90CompoundReader.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <exception>
#include <memory>

#include "../../CorruptIndexException.hpp"
#include "../../IOException.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/ChecksumIndexInput.hpp"
#include "../../store/Directory.hpp"
#include "../../store/IndexInput.hpp"
#include "../../store/IOContext.hpp"
#include "../CodecUtil.hpp"
#include "Lucene90CompoundFormat.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Lucene90CompoundReader::Lucene90CompoundReader(lucene::store::Directory& directory,
                                               const lucene::index::SegmentInfo& si,
                                               const lucene::store::IOContext& context)
    : directory_(directory), segmentName_(si.getName()) {

  const std::string dataFileName =
      lucene::index::IndexFileNames::segmentFileName(segmentName_, "", Lucene90CompoundFormat::DATA_EXTENSION);
  const std::string entriesFileName =
      lucene::index::IndexFileNames::segmentFileName(segmentName_, "", Lucene90CompoundFormat::ENTRIES_EXTENSION);

  // 1. Read .cfe entries (sets version_ as side-effect).
  readEntries(si.getId().data(), directory_, entriesFileName);

  // 2. Compute expected .cfs length:
  //    max(offset + length) over all entries  +  footerLength
  //    (or just headerLength when empty)
  int64_t maxEnd = static_cast<int64_t>(
      CodecUtil::indexHeaderLength(Lucene90CompoundFormat::DATA_CODEC, ""));
  for (const auto& kv : entries_) {
    int64_t end = kv.second.offset + kv.second.length;
    if (end > maxEnd) maxEnd = end;
  }
  int64_t expectedLength = maxEnd + CodecUtil::footerLength();

  // 3. Open .cfs.
  handle_ = directory_.openInput(dataFileName, context);

  bool success = false;
  try {
    CodecUtil::checkIndexHeader(*handle_, Lucene90CompoundFormat::DATA_CODEC,
                                version_, version_,
                                si.getId().data(), "");

    // Cheap footer structure validation (no full-file checksum).
    CodecUtil::retrieveChecksum(*handle_);

    // Validate total length.
    if (handle_->length() != expectedLength) {
      throw lucene::CorruptIndexException(
          "length should be " + std::to_string(expectedLength) +
          " bytes, but is " + std::to_string(handle_->length()) + " instead");
    }

    success = true;
  } catch (...) {
    if (!success) {
      try { handle_->close(); } catch (...) {}
    }
    throw;
  }
}

// ---------------------------------------------------------------------------
// Destructor
// ---------------------------------------------------------------------------

Lucene90CompoundReader::~Lucene90CompoundReader() {
  if (!closed_ && handle_) {
    try { handle_->close(); } catch (...) {}
  }
}

// ---------------------------------------------------------------------------
// readEntries — parses the .cfe file
// ---------------------------------------------------------------------------

void Lucene90CompoundReader::readEntries(const uint8_t* segmentID,
                                         lucene::store::Directory& dir,
                                         const std::string& entriesFileName) {
  auto entriesStream = dir.openChecksumInput(entriesFileName, lucene::store::IOContext::READONCE_CTX());

  std::exception_ptr priorE;
  try {
    version_ = CodecUtil::checkIndexHeader(
        *entriesStream, Lucene90CompoundFormat::ENTRY_CODEC,
        Lucene90CompoundFormat::VERSION_START, Lucene90CompoundFormat::VERSION_CURRENT,
        segmentID, "");

    const int numEntries = entriesStream->readVInt();
    for (int i = 0; i < numEntries; ++i) {
      const std::string id = entriesStream->readString();
      if (entries_.count(id) != 0) {
        throw lucene::CorruptIndexException(
            "Duplicate cfs entry id=" + id + " in CFS");
      }
      FileEntry fe;
      fe.offset = entriesStream->readLong();
      fe.length = entriesStream->readLong();
      entries_[id] = fe;
    }
  } catch (...) {
    priorE = std::current_exception();
  }

  CodecUtil::checkFooter(*entriesStream, priorE);
}

// ---------------------------------------------------------------------------
// ensureOpen
// ---------------------------------------------------------------------------

void Lucene90CompoundReader::ensureOpen() const {
  if (closed_) {
    throw lucene::IllegalStateException("this Directory is closed");
  }
}

// ---------------------------------------------------------------------------
// close
// ---------------------------------------------------------------------------

void Lucene90CompoundReader::close() {
  if (!closed_) {
    closed_ = true;
    if (handle_) {
      handle_->close();
    }
  }
}

// ---------------------------------------------------------------------------
// listAll
// ---------------------------------------------------------------------------

std::vector<std::string> Lucene90CompoundReader::listAll() {
  ensureOpen();
  std::vector<std::string> result;
  result.reserve(entries_.size());
  for (const auto& kv : entries_) {
    // Prepend the segment name to the stripped key (matching Java).
    result.push_back(segmentName_ + kv.first);
  }
  std::sort(result.begin(), result.end());
  return result;
}

// ---------------------------------------------------------------------------
// fileLength
// ---------------------------------------------------------------------------

int64_t Lucene90CompoundReader::fileLength(const std::string& name) {
  ensureOpen();
  const std::string id = lucene::index::IndexFileNames::stripSegmentName(name);
  auto it = entries_.find(id);
  if (it == entries_.end()) {
    throw lucene::IOException("No sub-file with id=" + id +
                              " found in compound file (fileName=" + name + ")");
  }
  return it->second.length;
}

// ---------------------------------------------------------------------------
// openInput
// ---------------------------------------------------------------------------

std::shared_ptr<lucene::store::IndexInput> Lucene90CompoundReader::openInput(
    const std::string& name, const lucene::store::IOContext& /*ctx*/) {
  ensureOpen();
  const std::string id = lucene::index::IndexFileNames::stripSegmentName(name);
  auto it = entries_.find(id);
  if (it == entries_.end()) {
    const std::string dataFileName =
        lucene::index::IndexFileNames::segmentFileName(segmentName_, "", Lucene90CompoundFormat::DATA_EXTENSION);
    throw lucene::IOException(
        "No sub-file with id=" + id +
        " found in compound file \"" + dataFileName +
        "\" (fileName=" + name + ")");
  }
  return handle_->slice(name, it->second.offset, it->second.length);
}

// ---------------------------------------------------------------------------
// Unsupported mutations
// ---------------------------------------------------------------------------

void Lucene90CompoundReader::deleteFile(const std::string& /*name*/) {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: deleteFile not supported (read-only directory)");
}

std::shared_ptr<lucene::store::IndexOutput> Lucene90CompoundReader::createOutput(
    const std::string& /*name*/, const lucene::store::IOContext& /*ctx*/) {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: createOutput not supported (read-only directory)");
}

std::shared_ptr<lucene::store::IndexOutput> Lucene90CompoundReader::createTempOutput(
    const std::string& /*prefix*/, const std::string& /*suffix*/,
    const lucene::store::IOContext& /*ctx*/) {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: createTempOutput not supported (read-only directory)");
}

void Lucene90CompoundReader::sync(const std::set<std::string>& /*names*/) {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: sync not supported (read-only directory)");
}

void Lucene90CompoundReader::syncMetaData() {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: syncMetaData not supported (read-only directory)");
}

void Lucene90CompoundReader::rename(const std::string& /*source*/,
                                    const std::string& /*dest*/) {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: rename not supported (read-only directory)");
}

std::shared_ptr<lucene::store::Lock> Lucene90CompoundReader::obtainLock(
    const std::string& /*name*/) {
  throw lucene::UnsupportedOperationException(
      "Lucene90CompoundReader: obtainLock not supported (read-only directory)");
}

}  // namespace lucene::codecs::lucene90
