#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.compressing.FieldsIndexWriter
// (Lucene 9.7.0).
//
// Writes the .fdx chunk-offset index used by CompressingStoredFieldsWriter.
// Counterpart to FieldsIndexReader (Phase 2 Task 23).
//
// Phase 4 Task 10.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace lucene::store {
class Directory;
class IOContext;
class IndexOutput;
}  // namespace lucene::store

namespace lucene::codecs::lucene90::compressing {

/**
 * Writes the .fdx index file for stored-fields chunks.
 *
 * For each block of compressed stored fields, writes:
 *   - numDocs in the block
 *   - start file-pointer of the block
 *
 * At finish(), encodes these as two DirectMonotonicWriter arrays and writes
 * to the .fdx file with metadata to the metaOut stream.
 */
class FieldsIndexWriter {
 public:
  static constexpr int VERSION_START = 0;
  static constexpr int VERSION_CURRENT = 0;

  /**
   * Create a new FieldsIndexWriter.
   *
   * @param dir        Directory to store temp and final index files.
   * @param name       Segment name (e.g., "_0").
   * @param suffix     Segment suffix (e.g., "" or "cfs").
   * @param extension  File extension (e.g., "fdx").
   * @param codecName  Codec name base (e.g., "Lucene90FieldsIndex").
   * @param id         16-byte segment ID.
   * @param blockShift Log2 of block size for DirectMonotonicWriter.
   * @param ioContext  IOContext for file operations.
   */
  FieldsIndexWriter(lucene::store::Directory& dir,
                    const std::string& name,
                    const std::string& suffix,
                    const std::string& extension,
                    const std::string& codecName,
                    const uint8_t* id16,
                    int blockShift,
                    const lucene::store::IOContext& ioContext);

  ~FieldsIndexWriter();

  // Non-copyable (owns temp files)
  FieldsIndexWriter(const FieldsIndexWriter&) = delete;
  FieldsIndexWriter& operator=(const FieldsIndexWriter&) = delete;

  /**
   * Record the start of a new chunk.
   *
   * @param numDocs      Number of docs in this chunk.
   * @param startPointer File offset where chunk starts in .fdt.
   */
  void writeIndex(int numDocs, int64_t startPointer);

  /**
   * Write the index to the final .fdx file and metadata to metaOut.
   * Called exactly once after all chunks have been recorded.
   *
   * @param numDocs   Expected total number of docs (for validation).
   * @param maxPointer Maximum file pointer (final position in .fdt).
   * @param metaOut   Stream to write index metadata (to .fdm).
   */
  void finish(int numDocs, int64_t maxPointer,
              lucene::store::IndexOutput& metaOut);

  /**
   * Close and clean up temp files.
   * Safe to call multiple times.
   */
  void close();

 private:
  lucene::store::Directory& dir_;
  std::string name_;
  std::string suffix_;
  std::string extension_;
  std::string codecName_;
  const uint8_t* id16_;
  int blockShift_;
  const lucene::store::IOContext& ioContext_;

  std::shared_ptr<lucene::store::IndexOutput> docsOut_;
  std::shared_ptr<lucene::store::IndexOutput> filePointersOut_;

  int totalDocs_{0};
  int totalChunks_{0};
  int64_t previousFP_{0};
};

}  // namespace lucene::codecs::lucene90::compressing
