#include "StoredFieldsConsumer.hpp"

#include <optional>
#include <stdexcept>
#include <memory>

#include "FieldInfo.hpp"
#include "IndexableField.hpp"
#include "SegmentInfo.hpp"
#include "../codecs/StoredFieldsWriter.hpp"
#include "../codecs/SegmentWriteState.hpp"
#include "../codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.hpp"
#include "../codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.hpp"
#include "../store/Directory.hpp"
#include "../store/IOContext.hpp"
#include "../BytesRef.hpp"

namespace lucene::index {

// ============================================================================
// StoredFieldsConsumer implementation
// ============================================================================

StoredFieldsConsumer::StoredFieldsConsumer(lucene::store::Directory& directory,
                                           const lucene::index::SegmentInfo& si,
                                           const lucene::store::IOContext& context) {
  // Create the underlying Lucene90CompressingStoredFieldsWriter
  // Use default compression settings (BEST_SPEED, chunkSize=64KB, maxDocsPerChunk=128)
  // Must match Lucene95Codec::storedFieldsFormat() parameters exactly so the
  // reader's codec header check passes:
  //   formatName="Lucene90StoredFieldsFastData", BEST_SPEED, chunkSize=16384,
  //   maxDocsPerChunk=128, blockShift=10.
  writer_ = std::make_unique<lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsWriter>(
      directory,
      si,
      "",  // segmentSuffix
      context,
      "Lucene90StoredFieldsFastData",  // formatName (must match Lucene95Codec)
      lucene::codecs::lucene90::compressing::CompressionMode::BEST_SPEED,
      16384,  // chunkSize = 16 KB  (Lucene95Codec default)
      128,    // maxDocsPerChunk = 128
      10);    // blockShift = 10
}

StoredFieldsConsumer::~StoredFieldsConsumer() {
  if (writer_) {
    try {
      writer_->close();
    } catch (...) {
      // Suppress exceptions in destructor
    }
  }
}

void StoredFieldsConsumer::startDocument(int32_t docID) {
  // Assert lastDoc < docID (mirror Java implementation)
  if (lastDoc_ >= docID) {
    throw std::runtime_error("Document IDs must be strictly increasing");
  }

  // Fill any gaps with empty documents
  while (lastDoc_ + 1 < docID) {
    writer_->startDocument();
    writer_->finishDocument();
    lastDoc_++;
  }

  writer_->startDocument();
  lastDoc_ = docID;  // track that we've started this docID
}

void StoredFieldsConsumer::writeField(const FieldInfo& fieldInfo, const IndexableField& field) {
  // Dispatch to the appropriate typed overload based on field value type

  // Try binary value first
  lucene::util::BytesRef binaryValue = field.binaryValue();
  if (binaryValue.length > 0) {
    writer_->writeField(fieldInfo, binaryValue.bytes.data(), binaryValue.length);
    return;
  }

  // Try string value
  const std::string* stringValue = field.stringValue();
  if (stringValue != nullptr) {
    writer_->writeField(fieldInfo, *stringValue);
    return;
  }

  // Try numeric long value
  std::optional<int64_t> longValue = field.numericValueLong();
  if (longValue.has_value()) {
    writer_->writeField(fieldInfo, longValue.value());
    return;
  }

  // Try numeric double value
  std::optional<double> doubleValue = field.numericValueDouble();
  if (doubleValue.has_value()) {
    writer_->writeField(fieldInfo, doubleValue.value());
    return;
  }

  // No value found — this should not happen in normal operation
  throw std::runtime_error("Field \"" + fieldInfo.getName() + "\" has no value");
}

void StoredFieldsConsumer::finishDocument() { writer_->finishDocument(); }

void StoredFieldsConsumer::finish(int32_t maxDoc) {
  // Fill remaining gaps up to maxDoc (gap-fill for docs between lastDoc_ and maxDoc-1)
  // startDocument() already updates lastDoc_, so don't double-increment.
  while (lastDoc_ < maxDoc - 1) {
    int32_t nextDocID = lastDoc_ + 1;
    startDocument(nextDocID);
    finishDocument();
    // lastDoc_ was set to nextDocID inside startDocument(); no manual increment needed.
  }
}

void StoredFieldsConsumer::flush(lucene::codecs::SegmentWriteState& state) {
  if (writer_) {
    // Get FieldInfos from state
    int32_t numDocs = state.segmentInfo->maxDoc();
    writer_->finish(*state.fieldInfos, numDocs);
    writer_->close();
  }
}

void StoredFieldsConsumer::abort() {
  if (writer_) {
    try {
      writer_->close();
    } catch (...) {
      // Suppress exceptions during abort
    }
  }
}

}  // namespace lucene::index
