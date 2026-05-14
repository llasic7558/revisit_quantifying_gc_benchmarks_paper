#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsFormat
// (Lucene 9.7.0).  Read-side only (fieldsWriter deferred to Phase 4).
//
// Phase 2 Task 23.

#include <memory>
#include <string>

#include "../../StoredFieldsFormat.hpp"

namespace lucene::store {
class Directory;
class IOContext;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs::lucene90::compressing {

/** Compression algorithm used for stored-fields chunks. */
enum class CompressionMode {
  /** LZ4 with preset dictionary — fast speed (default for Lucene90). */
  BEST_SPEED,
  /** Deflate with preset dictionary — best compression ratio. */
  BEST_COMPRESSION,
};

/**
 * Chunk-compressed stored-fields format (read-side).
 *
 * Mirrors Lucene90CompressingStoredFieldsFormat which takes:
 *   formatName, segmentSuffix, compressionMode, chunkSize, maxDocsPerChunk, blockShift
 */
class Lucene90CompressingStoredFieldsFormat : public lucene::codecs::StoredFieldsFormat {
 public:
  Lucene90CompressingStoredFieldsFormat(std::string formatName,
                                         std::string segmentSuffix,
                                         CompressionMode compressionMode,
                                         int chunkSize,
                                         int maxDocsPerChunk,
                                         int blockShift);

  std::shared_ptr<lucene::codecs::StoredFieldsReader> fieldsReader(
      lucene::store::Directory& directory,
      const lucene::index::SegmentInfo& si,
      const lucene::index::FieldInfos& fn,
      const lucene::store::IOContext& context) override;

  const std::string& formatName()     const { return formatName_; }
  const std::string& segmentSuffix()  const { return segmentSuffix_; }
  CompressionMode    compressionMode() const { return compressionMode_; }
  int chunkSize()       const { return chunkSize_; }
  int maxDocsPerChunk() const { return maxDocsPerChunk_; }
  int blockShift()      const { return blockShift_; }

 private:
  std::string     formatName_;
  std::string     segmentSuffix_;
  CompressionMode compressionMode_;
  int             chunkSize_;
  int             maxDocsPerChunk_;
  int             blockShift_;
};

}  // namespace lucene::codecs::lucene90::compressing
