// C++ port of org.apache.lucene.codecs.lucene90.Lucene90NormsConsumer
// (Lucene 9.7.0).
//
// Phase 4 Task 12.

#include "Lucene90NormsConsumer.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <memory>
#include <stdexcept>

#include "Lucene90NormsFormat.hpp"
#include "../CodecUtil.hpp"
#include "../SegmentWriteState.hpp"
#include "../../IOException.hpp"
#include "../NormsProducer.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/NumericDocValues.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/Directory.hpp"
#include "../../store/IndexOutput.hpp"
#include "../../store/IOContext.hpp"

namespace lucene::codecs::lucene90 {

// ============================================================================
// Constructor
// ============================================================================

Lucene90NormsConsumer::Lucene90NormsConsumer(
    const lucene::codecs::SegmentWriteState& state,
    const std::string& dataCodec,
    const std::string& dataExtension,
    const std::string& metaCodec,
    const std::string& metaExtension)
    : maxDoc_(state.segmentInfo->maxDoc()) {

  bool success = false;
  try {
    // Open .nvd (data) file
    std::string dataName = lucene::index::IndexFileNames::segmentFileName(
        state.segmentInfo->getName(), state.segmentSuffix, dataExtension);
    data_ = state.directory->createOutput(dataName, state.context);
    lucene::codecs::CodecUtil::writeIndexHeader(
        *data_, dataCodec,
        Lucene90NormsFormat::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // Open .nvm (metadata) file
    std::string metaName = lucene::index::IndexFileNames::segmentFileName(
        state.segmentInfo->getName(), state.segmentSuffix, metaExtension);
    meta_ = state.directory->createOutput(metaName, state.context);
    lucene::codecs::CodecUtil::writeIndexHeader(
        *meta_, metaCodec,
        Lucene90NormsFormat::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    success = true;
  } catch (...) {
    if (!success) {
      try { if (data_) data_->close(); } catch (...) {}
      try { if (meta_) meta_->close(); } catch (...) {}
      throw;
    }
  }
}

// ============================================================================
// Destructor
// ============================================================================

Lucene90NormsConsumer::~Lucene90NormsConsumer() {
  if (data_ || meta_) {
    try { close(); } catch (...) {}
  }
}

// ============================================================================
// addNormsField
// ============================================================================

void Lucene90NormsConsumer::addNormsField(
    const lucene::index::FieldInfo& field,
    std::shared_ptr<lucene::codecs::NormsProducer> normsProducer) {

  auto values = normsProducer->getNorms(field);

  // Scan all values to determine min/max and count docs.
  int32_t numDocsWithValue = 0;
  int64_t min = std::numeric_limits<int64_t>::max();
  int64_t max = std::numeric_limits<int64_t>::min();

  for (int doc = values->nextDoc();
       doc != DocIdSetIterator::NO_MORE_DOCS;
       doc = values->nextDoc()) {
    numDocsWithValue++;
    int64_t v = values->longValue();
    min = std::min(min, v);
    max = std::max(max, v);
  }

  assert(numDocsWithValue <= maxDoc_);

  // Write field number to metadata
  meta_->writeInt(field.getFieldNumber());

  // Check for empty (no docs with value) or dense (all docs have value)
  if (numDocsWithValue == 0) {
    // Empty field: write flags indicating no sparse index
    meta_->writeLong(-2);  // docsWithFieldOffset
    meta_->writeLong(0L);  // docsWithFieldLength
    meta_->writeShort(static_cast<int16_t>(-1));  // jumpTableEntryCount
    meta_->writeByte(static_cast<uint8_t>(-1));   // denseRankPower
  } else if (numDocsWithValue == maxDoc_) {
    // Dense field: all docs have a value
    meta_->writeLong(-1);  // docsWithFieldOffset
    meta_->writeLong(0L);  // docsWithFieldLength
    meta_->writeShort(static_cast<int16_t>(-1));  // jumpTableEntryCount
    meta_->writeByte(static_cast<uint8_t>(-1));   // denseRankPower
  } else {
    // Sparse field: Phase 4 restriction — throw
    throw lucene::UnsupportedOperationException(
        "sparse norms not in Phase 4");
  }

  // Write count of docs with values
  meta_->writeInt(numDocsWithValue);

  // Determine bytes per value based on min/max range
  int8_t bytesPerValue = Lucene90NormsConsumer::numBytesPerValue(min, max);
  meta_->writeByte(static_cast<uint8_t>(bytesPerValue));

  // If constant (all values the same), store the value in metadata
  if (bytesPerValue == 0) {
    meta_->writeLong(min);
  } else {
    // Write offset where norm data begins in .nvd
    meta_->writeLong(data_->getFilePointer());

    // Write all norm values to .nvd
    values = normsProducer->getNorms(field);
    writeValues(values, bytesPerValue, *data_);
  }
}

// ============================================================================
// close
// ============================================================================

void Lucene90NormsConsumer::close() {
  bool success = false;
  try {
    if (meta_) {
      meta_->writeInt(-1);  // EOF marker
      lucene::codecs::CodecUtil::writeFooter(*meta_);
    }
    if (data_) {
      lucene::codecs::CodecUtil::writeFooter(*data_);
    }
    success = true;
  } catch (...) {
    if (success) {
      try { if (data_) data_->close(); } catch (...) {}
      try { if (meta_) meta_->close(); } catch (...) {}
    } else {
      try { if (data_) data_->close(); } catch (...) {}
      try { if (meta_) meta_->close(); } catch (...) {}
    }
    throw;
  }

  if (success) {
    try { if (data_) data_->close(); } catch (...) {}
    try { if (meta_) meta_->close(); } catch (...) {}
  }
  data_.reset();
  meta_.reset();
}

// ============================================================================
// numBytesPerValue (static helper)
// ============================================================================

int8_t Lucene90NormsConsumer::numBytesPerValue(int64_t min, int64_t max) {
  if (min >= max) {
    return 0;  // Constant value
  } else if (min >= std::numeric_limits<int8_t>::min() &&
             max <= std::numeric_limits<int8_t>::max()) {
    return 1;  // 1 byte per value
  } else if (min >= std::numeric_limits<int16_t>::min() &&
             max <= std::numeric_limits<int16_t>::max()) {
    return 2;  // 2 bytes per value
  } else if (min >= std::numeric_limits<int32_t>::min() &&
             max <= std::numeric_limits<int32_t>::max()) {
    return 4;  // 4 bytes per value
  } else {
    return 8;  // 8 bytes per value
  }
}

// ============================================================================
// writeValues (static helper)
// ============================================================================

void Lucene90NormsConsumer::writeValues(
    std::shared_ptr<lucene::index::NumericDocValues> values,
    int8_t numBytesPerValue,
    lucene::store::IndexOutput& out) {

  for (int doc = values->nextDoc();
       doc != DocIdSetIterator::NO_MORE_DOCS;
       doc = values->nextDoc()) {
    int64_t value = values->longValue();
    switch (numBytesPerValue) {
      case 1:
        out.writeByte(static_cast<uint8_t>(value));
        break;
      case 2:
        out.writeShort(static_cast<int16_t>(value));
        break;
      case 4:
        out.writeInt(static_cast<int32_t>(value));
        break;
      case 8:
        out.writeLong(value);
        break;
      default:
        throw std::logic_error("Invalid numBytesPerValue: " +
                               std::to_string(numBytesPerValue));
    }
  }
}

}  // namespace lucene::codecs::lucene90
