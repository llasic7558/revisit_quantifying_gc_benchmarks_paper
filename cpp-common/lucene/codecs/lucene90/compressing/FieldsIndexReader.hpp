#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.compressing.FieldsIndexReader
// (Lucene 9.7.0).
//
// Reads the .fdx index file: maps docID → chunk start file-pointer in .fdt.
// Uses DirectMonotonicReader (two monotonic arrays: docs and startPointers).
//
// Phase 2 Task 23.

#include <cstdint>
#include <memory>

#include "../../../store/DataInput.hpp"

namespace lucene::store {
class Directory;
class IOContext;
class IndexInput;
}  // namespace lucene::store

namespace lucene::util::packed {
class DirectMonotonicReader;
}  // namespace lucene::util::packed

namespace lucene::codecs::lucene90::compressing {

/**
 * Reads the .fdx index for a stored-fields segment.
 *
 * Metadata is loaded from the .fdm stream passed in at construction time
 * (mirroring Java FieldsIndexReader which reads from metaIn passed by the
 * calling Lucene90CompressingStoredFieldsReader constructor).
 *
 * getStartPointer(docID) returns the byte offset in the .fdt file at which
 * the chunk containing docID starts.
 */
class FieldsIndexReader {
 public:
  // Constants mirroring FieldsIndexWriter
  static constexpr int VERSION_START   = 0;
  static constexpr int VERSION_CURRENT = 0;

  /**
   * Open the .fdx file and load the index.
   *
   * @param dir       Directory containing the index files.
   * @param name      Segment name (e.g. "_0").
   * @param suffix    Segment suffix (e.g. "" or "cfs").
   * @param extension File extension (always "fdx").
   * @param codecName Codec name base (e.g. "Lucene90FieldsIndex").
   * @param id        16-byte segment ID from SegmentInfo.
   * @param metaIn    ChecksumIndexInput positioned in the .fdm file; fields
   *                  are consumed in the same order as FieldsIndexWriter writes them.
   */
  FieldsIndexReader(lucene::store::Directory& dir,
                    const std::string& name,
                    const std::string& suffix,
                    const std::string& extension,
                    const std::string& codecName,
                    const uint8_t* id16,
                    lucene::store::DataInput& metaIn);

  ~FieldsIndexReader();

  // Non-copyable (owns IndexInput)
  FieldsIndexReader(const FieldsIndexReader&) = delete;
  FieldsIndexReader& operator=(const FieldsIndexReader&) = delete;

  /**
   * Returns the start file-pointer of the chunk containing docID.
   * Mirrors FieldsIndexReader.getStartPointer(int).
   */
  int64_t getStartPointer(int docID) const;

  /**
   * Maximum file-pointer written to the .fdx; used to validate the data file.
   */
  int64_t getMaxPointer() const { return maxPointer_; }

  /** Check integrity (checksum) of the index file. */
  void checkIntegrity();

  /** Close the underlying IndexInput. */
  void close();

 private:
  int maxDoc_;
  int blockShift_;
  int numChunks_;

  int64_t docsStartPointer_;
  int64_t docsEndPointer_;
  int64_t startPointersStartPointer_;
  int64_t startPointersEndPointer_;
  int64_t maxPointer_;

  struct Impl;
  std::unique_ptr<Impl> impl_;  // holds IndexInput + DirectMonotonicReaders
};

}  // namespace lucene::codecs::lucene90::compressing
