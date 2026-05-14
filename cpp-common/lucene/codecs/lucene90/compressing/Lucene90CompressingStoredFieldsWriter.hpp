#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsWriter
// (Lucene 9.7.0).
//
// Phase 4 Task 11.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../StoredFieldsWriter.hpp"
#include "Lucene90CompressingStoredFieldsFormat.hpp"  // CompressionMode
#include "../../../store/DataOutput.hpp"

namespace lucene::store {
class Directory;
class IOContext;
class IndexOutput;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
class FieldInfo;
}  // namespace lucene::index

namespace lucene::codecs::lucene90::compressing {

class FieldsIndexWriter;

// ---------------------------------------------------------------------------
// BufDataOutput — simple DataOutput that appends bytes to a vector.
// Used as the per-chunk buffer for uncompressed stored-field data.
// ---------------------------------------------------------------------------
class BufDataOutput final : public lucene::store::DataOutput {
 public:
  void writeByte(uint8_t b) override { buf_.push_back(b); }
  void writeBytes(const uint8_t* src, size_t len) override {
    buf_.insert(buf_.end(), src, src + len);
  }
  void reset() { buf_.clear(); }
  size_t size() const { return buf_.size(); }
  const uint8_t* data() const { return buf_.data(); }

 private:
  std::vector<uint8_t> buf_;
};

/**
 * StoredFieldsWriter for Lucene90's chunk-compressed format.
 *
 * Writes three files:
 *   .fdt  — chunk data (LZ4-compressed stored-field payloads)
 *   .fdx  — per-document chunk-offset index (via FieldsIndexWriter)
 *   .fdm  — segment metadata (chunkSize, dirty counts, .fdx meta)
 *
 * Each chunk contains at most {@code maxDocsPerChunk} documents or
 * {@code chunkSize} bytes of uncompressed data (whichever is hit first).
 * If the final flush is forced (not triggered organically) the chunk is
 * marked as a "dirty chunk" in the header flags.
 */
class Lucene90CompressingStoredFieldsWriter : public lucene::codecs::StoredFieldsWriter {
 public:
  // -------------------------------------------------------------------------
  // Constants (mirroring Lucene90CompressingStoredFieldsReader)
  // -------------------------------------------------------------------------
  static constexpr const char* FIELDS_EXTENSION  = "fdt";
  static constexpr const char* INDEX_EXTENSION   = "fdx";
  static constexpr const char* META_EXTENSION    = "fdm";
  static constexpr const char* INDEX_CODEC_NAME  = "Lucene90FieldsIndex";

  static constexpr int32_t STRING         = 0x00;
  static constexpr int32_t BYTE_ARR       = 0x01;
  static constexpr int32_t NUMERIC_INT    = 0x02;
  static constexpr int32_t NUMERIC_FLOAT  = 0x03;
  static constexpr int32_t NUMERIC_LONG   = 0x04;
  static constexpr int32_t NUMERIC_DOUBLE = 0x05;

  // TYPE_BITS = bitsRequired(NUMERIC_DOUBLE=5) = 3
  static constexpr int32_t TYPE_BITS = 3;
  static constexpr int32_t TYPE_MASK = (1 << TYPE_BITS) - 1;  // 0x07

  static constexpr int32_t VERSION_START   = 1;
  static constexpr int32_t VERSION_CURRENT = VERSION_START;
  static constexpr int32_t META_VERSION_START = 0;

  // Long encoding constants (for writeTLong)
  static constexpr int64_t SECOND          = 1000LL;
  static constexpr int64_t HOUR            = 60LL * 60LL * SECOND;
  static constexpr int64_t DAY             = 24LL * HOUR;
  static constexpr int32_t SECOND_ENCODING = 0x40;
  static constexpr int32_t HOUR_ENCODING   = 0x80;
  static constexpr int32_t DAY_ENCODING    = 0xC0;

  // -0 markers
  static constexpr int32_t NEGATIVE_ZERO_FLOAT  = 0x80000000;  // Float.floatToIntBits(-0f)
  static constexpr int64_t NEGATIVE_ZERO_DOUBLE = static_cast<int64_t>(0x8000000000000000LL);

  // -------------------------------------------------------------------------
  // Construction
  // -------------------------------------------------------------------------

  /**
   * Open a stored-fields writer.
   *
   * @param directory      Directory to write files to.
   * @param si             SegmentInfo for the segment being written.
   * @param segmentSuffix  Suffix for segment file names (usually "").
   * @param context        IOContext for file operations.
   * @param formatName     Codec format name written to the .fdt header.
   * @param compressionMode Compression algorithm (only BEST_SPEED/LZ4 is
   *                        currently used at write-time).
   * @param chunkSize      Target uncompressed bytes per chunk.
   * @param maxDocsPerChunk Maximum docs in a single chunk.
   * @param blockShift     blockShift for FieldsIndexWriter DirectMonotonicWriter.
   */
  Lucene90CompressingStoredFieldsWriter(lucene::store::Directory& directory,
                                         const lucene::index::SegmentInfo& si,
                                         const std::string& segmentSuffix,
                                         const lucene::store::IOContext& context,
                                         const std::string& formatName,
                                         CompressionMode compressionMode,
                                         int32_t chunkSize,
                                         int32_t maxDocsPerChunk,
                                         int32_t blockShift);

  ~Lucene90CompressingStoredFieldsWriter() override;

  // Non-copyable
  Lucene90CompressingStoredFieldsWriter(const Lucene90CompressingStoredFieldsWriter&) = delete;
  Lucene90CompressingStoredFieldsWriter& operator=(
      const Lucene90CompressingStoredFieldsWriter&) = delete;

  // -------------------------------------------------------------------------
  // StoredFieldsWriter interface
  // -------------------------------------------------------------------------

  void startDocument() override;
  void finishDocument() override;

  /** Write a stored int field. */
  void writeField(const lucene::index::FieldInfo& info, int value) override;

  /** Write a stored int64 field. */
  void writeField(const lucene::index::FieldInfo& info, int64_t value) override;

  /** Write a stored float field. */
  void writeField(const lucene::index::FieldInfo& info, float value) override;

  /** Write a stored double field. */
  void writeField(const lucene::index::FieldInfo& info, double value) override;

  /** Write a stored binary field (bytes). */
  void writeField(const lucene::index::FieldInfo& info,
                  const uint8_t* bytes, size_t len) override;

  /** Write a stored string field. */
  void writeField(const lucene::index::FieldInfo& info,
                  const std::string& value) override;

  /** Flush any remaining docs and write the footer. */
  void finish(const lucene::index::FieldInfos& fieldInfos, int32_t numDocs) override;

  /** Close streams. */
  void close() override;

  // -------------------------------------------------------------------------
  // Static encoding helpers (exposed for testing / readers)
  // -------------------------------------------------------------------------
  static void writeZFloat(lucene::store::DataOutput& out, float f);
  static void writeZDouble(lucene::store::DataOutput& out, double d);
  static void writeTLong(lucene::store::DataOutput& out, int64_t l);

 private:
  /** Returns true when we should flush the current buffered chunk. */
  bool triggerFlush() const;

  /**
   * Write compressed bytes using the LZ4WithPresetDict format expected by
   * Lucene90CompressingStoredFieldsReader.
   *
   * Format: VInt(dictLength), VInt(blockLength),
   *         [VInt(compressedLen), compressed_bytes]* for dict then each block.
   *
   * @param bytes  Source byte buffer.
   * @param off    Start offset in bytes.
   * @param len    Number of bytes to compress.
   * @param out    Output stream (the .fdt file).
   * @param sliced True if the chunk was written as sliced (unused here; we always use
   *               the preset-dict format regardless).
   */
  void compressLZ4WithPresetDict(const uint8_t* bytes, int32_t off, int32_t len,
                                  lucene::store::IndexOutput& out, bool sliced);

  /**
   * Flush the current buffered docs as one compressed chunk.
   * @param force  If true this is a "dirty" chunk (not triggered organically).
   */
  void flush(bool force);

  // Write the per-chunk header to fieldsStream_.
  void writeHeader(int32_t docBase, int32_t numBufferedDocs,
                   const int32_t* numStoredFields,
                   const int32_t* lengths,
                   bool sliced, bool dirtyChunk);

  // -------------------------------------------------------------------------
  // Members
  // -------------------------------------------------------------------------
  std::string segment_;
  CompressionMode compressionMode_;
  int32_t chunkSize_;
  int32_t maxDocsPerChunk_;

  std::shared_ptr<lucene::store::IndexOutput> metaStream_;
  std::shared_ptr<lucene::store::IndexOutput> fieldsStream_;
  std::unique_ptr<FieldsIndexWriter> indexWriter_;

  // Per-doc buffering
  BufDataOutput bufferedDocs_;            // raw uncompressed bytes for current chunk
  std::vector<int32_t> numStoredFields_;  // numStoredFields_[i] = fields in doc i
  std::vector<int32_t> endOffsets_;       // endOffsets_[i] = end byte offset of doc i in bufferedDocs_

  int32_t docBase_;            // absolute doc ID of first doc in current chunk
  int32_t numBufferedDocs_;    // number of docs buffered so far
  int32_t numStoredFieldsInDoc_; // fields written in current document

  // Statistics
  int64_t numChunks_;
  int64_t numDirtyChunks_;
  int64_t numDirtyDocs_;

  bool closed_;
};

}  // namespace lucene::codecs::lucene90::compressing
