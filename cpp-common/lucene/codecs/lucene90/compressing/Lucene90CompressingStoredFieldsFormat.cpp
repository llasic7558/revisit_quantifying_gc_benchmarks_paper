// C++ port of org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsFormat
// (Lucene 9.7.0).  Read-side only.
//
// Phase 2 Task 23.

#include "Lucene90CompressingStoredFieldsFormat.hpp"
#include "Lucene90CompressingStoredFieldsReader.hpp"
#include <memory>
#include <stdexcept>
#include <utility>

namespace lucene::codecs::lucene90::compressing {

Lucene90CompressingStoredFieldsFormat::Lucene90CompressingStoredFieldsFormat(
    std::string formatName,
    std::string segmentSuffix,
    CompressionMode compressionMode,
    int chunkSize,
    int maxDocsPerChunk,
    int blockShift)
    : formatName_(std::move(formatName)),
      segmentSuffix_(std::move(segmentSuffix)),
      compressionMode_(compressionMode),
      chunkSize_(chunkSize),
      maxDocsPerChunk_(maxDocsPerChunk),
      blockShift_(blockShift) {
  if (chunkSize < 1) {
    throw std::invalid_argument("chunkSize must be >= 1");
  }
  if (maxDocsPerChunk < 1) {
    throw std::invalid_argument("maxDocsPerChunk must be >= 1");
  }
}

std::shared_ptr<lucene::codecs::StoredFieldsReader>
Lucene90CompressingStoredFieldsFormat::fieldsReader(
    lucene::store::Directory& directory,
    const lucene::index::SegmentInfo& si,
    const lucene::index::FieldInfos& fn,
    const lucene::store::IOContext& context) {
  return std::make_shared<Lucene90CompressingStoredFieldsReader>(
      directory, si, segmentSuffix_, fn, context, formatName_, compressionMode_);
}

}  // namespace lucene::codecs::lucene90::compressing
