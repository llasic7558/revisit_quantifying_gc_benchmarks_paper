// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene94.Lucene94FieldInfosFormat.

#include "Lucene94FieldInfosFormat.hpp"

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <exception>
#include <utility>

#include "../../CorruptIndexException.hpp"
#include "../../IOException.hpp"
#include "../../index/DocValuesType.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/FieldInfos.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/ChecksumIndexInput.hpp"
#include "../../store/DataInput.hpp"
#include "../../store/DataOutput.hpp"
#include "../../store/Directory.hpp"
#include "../../store/IOContext.hpp"
#include "../../store/IndexOutput.hpp"
#include "../CodecUtil.hpp"

namespace lucene::codecs::lucene94 {

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

static lucene::index::IndexOptions getIndexOptions(uint8_t b) {
  using lucene::index::IndexOptions;
  switch (b) {
    case 0: return IndexOptions::NONE;
    case 1: return IndexOptions::DOCS;
    case 2: return IndexOptions::DOCS_AND_FREQS;
    case 3: return IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;
    case 4: return IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
    default:
      throw lucene::CorruptIndexException(
          "invalid IndexOptions byte: " + std::to_string(b));
  }
}

static uint8_t indexOptionsByte(lucene::index::IndexOptions opt) {
  using lucene::index::IndexOptions;
  switch (opt) {
    case IndexOptions::NONE:                                    return 0;
    case IndexOptions::DOCS:                                    return 1;
    case IndexOptions::DOCS_AND_FREQS:                          return 2;
    case IndexOptions::DOCS_AND_FREQS_AND_POSITIONS:            return 3;
    case IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS:return 4;
    default:
      throw std::logic_error("unhandled IndexOptions");
  }
}

// Java ordinals: NONE=0, NUMERIC=1, BINARY=2, SORTED=3, SORTED_SET=4, SORTED_NUMERIC=5
// Our C++ enum: NONE=0, NUMERIC=1, BINARY=2, SORTED=3, SORTED_NUMERIC=4, SORTED_SET=5
// Must map explicitly to preserve wire compatibility.
static lucene::index::DocValuesType getDocValuesType(uint8_t b) {
  using lucene::index::DocValuesType;
  switch (b) {
    case 0: return DocValuesType::NONE;
    case 1: return DocValuesType::NUMERIC;
    case 2: return DocValuesType::BINARY;
    case 3: return DocValuesType::SORTED;
    case 4: return DocValuesType::SORTED_SET;      // Java ordinal 4
    case 5: return DocValuesType::SORTED_NUMERIC;  // Java ordinal 5
    default:
      throw lucene::CorruptIndexException(
          "invalid DocValuesType byte: " + std::to_string(b));
  }
}

static uint8_t docValuesByte(lucene::index::DocValuesType t) {
  using lucene::index::DocValuesType;
  switch (t) {
    case DocValuesType::NONE:           return 0;
    case DocValuesType::NUMERIC:        return 1;
    case DocValuesType::BINARY:         return 2;
    case DocValuesType::SORTED:         return 3;
    case DocValuesType::SORTED_SET:     return 4;  // Java ordinal 4
    case DocValuesType::SORTED_NUMERIC: return 5;  // Java ordinal 5
    default:
      throw std::logic_error("unhandled DocValuesType");
  }
}

// ---------------------------------------------------------------------------
// read
// ---------------------------------------------------------------------------

std::shared_ptr<lucene::index::FieldInfos> Lucene94FieldInfosFormat::read(
    lucene::store::Directory& directory,
    const lucene::index::SegmentInfo& segmentInfo,
    const std::string& segmentSuffix,
    const lucene::store::IOContext& iocontext) {
  using lucene::index::FieldInfo;
  using lucene::index::FieldInfos;
  using lucene::index::IndexFileNames;

  const std::string fileName =
      IndexFileNames::segmentFileName(segmentInfo.getName(), segmentSuffix, EXTENSION);

  auto input = directory.openChecksumInput(fileName, iocontext);

  std::exception_ptr priorE = nullptr;
  std::vector<FieldInfo> infos;

  try {
    CodecUtil::checkIndexHeader(*input, CODEC_NAME, FORMAT_START, FORMAT_CURRENT,
                                segmentInfo.getId().data(), segmentSuffix);

    const int size = input->readVInt();
    infos.reserve(static_cast<size_t>(size));

    // Reuse previous field's attribute map when identical (mirrors Java).
    std::map<std::string, std::string> lastAttributes;

    for (int i = 0; i < size; ++i) {
      std::string name = input->readString();
      const int fieldNumber = input->readVInt();
      if (fieldNumber < 0) {
        throw lucene::CorruptIndexException(
            "invalid field number for field: " + name +
            ", fieldNumber=" + std::to_string(fieldNumber));
      }

      const uint8_t bits = input->readByte();
      const bool storeTermVector   = (bits & STORE_TERMVECTOR) != 0;
      const bool omitNorms         = (bits & OMIT_NORMS) != 0;
      const bool storePayloads     = (bits & STORE_PAYLOADS) != 0;
      const bool isSoftDeletesField = (bits & SOFT_DELETES_FIELD) != 0;

      const auto indexOptions  = getIndexOptions(input->readByte());
      const auto docValuesType = getDocValuesType(input->readByte());
      const int64_t dvGen = input->readLong();

      auto attributes = input->readMapOfStrings();
      if (attributes == lastAttributes) {
        attributes = lastAttributes;
      }
      lastAttributes = attributes;

      // Points.
      int pointDataDimensionCount = input->readVInt();
      int pointIndexDimensionCount = pointDataDimensionCount;
      int pointNumBytes = 0;
      if (pointDataDimensionCount != 0) {
        pointIndexDimensionCount = input->readVInt();
        pointNumBytes = input->readVInt();
      }

      // Vectors — Lucene94 always writes vectorEncoding + vectorSimilarityFunction,
      // regardless of vectorDimension (unlike Lucene90 which only wrote
      // vectorSimilarityFunction and only when vectorDimension > 0).
      const int vectorDimension = input->readVInt();
      input->readByte();  // vectorEncoding byte — consumed but not stored
      input->readByte();  // vectorSimilarityFunction byte — consumed but not stored
      (void)vectorDimension;

      try {
        infos.emplace_back(
            name,
            fieldNumber,
            storeTermVector,
            omitNorms,
            storePayloads,
            indexOptions,
            docValuesType,
            dvGen,
            std::move(attributes),
            pointDataDimensionCount,
            pointIndexDimensionCount,
            pointNumBytes,
            /*vectorDimension=*/0,
            isSoftDeletesField);
      } catch (const std::invalid_argument& e) {
        throw lucene::CorruptIndexException(
            "invalid fieldinfo for field: " + name +
            ", fieldNumber=" + std::to_string(fieldNumber) +
            ": " + e.what());
      }
    }
  } catch (...) {
    priorE = std::current_exception();
  }

  // Always validate footer; rethrows priorE if set, then checks CRC.
  CodecUtil::checkFooter(*input, priorE);

  return std::make_shared<lucene::index::FieldInfos>(std::move(infos));
}

// ---------------------------------------------------------------------------
// write
// ---------------------------------------------------------------------------

void Lucene94FieldInfosFormat::write(
    lucene::store::Directory& directory,
    const lucene::index::SegmentInfo& segmentInfo,
    const std::string& segmentSuffix,
    const lucene::index::FieldInfos& infos,
    const lucene::store::IOContext& iocontext) {
  using lucene::index::IndexFileNames;

  const std::string fileName =
      IndexFileNames::segmentFileName(segmentInfo.getName(), segmentSuffix, EXTENSION);

  auto output = directory.createOutput(fileName, iocontext);

  CodecUtil::writeIndexHeader(*output, CODEC_NAME, FORMAT_CURRENT,
                               segmentInfo.getId().data(), segmentSuffix);

  output->writeVInt(infos.size());

  for (const auto* fi : infos) {
    uint8_t bits = 0;
    if (fi->hasVectors())          bits |= STORE_TERMVECTOR;
    if (fi->omitsNorms())          bits |= OMIT_NORMS;
    if (fi->hasPayloads())         bits |= STORE_PAYLOADS;
    if (fi->isSoftDeletesField())  bits |= SOFT_DELETES_FIELD;

    output->writeString(fi->getName());
    output->writeVInt(fi->getFieldNumber());
    output->writeByte(bits);
    output->writeByte(indexOptionsByte(fi->getIndexOptions()));
    output->writeByte(docValuesByte(fi->getDocValuesType()));
    output->writeLong(fi->getDocValuesGen());
    output->writeMapOfStrings(fi->attributes());

    output->writeVInt(fi->getPointDimensionCount());
    if (fi->getPointDimensionCount() != 0) {
      output->writeVInt(fi->getPointIndexDimensionCount());
      output->writeVInt(fi->getPointNumBytes());
    }

    // vectorDimension + vectorEncoding + vectorSimilarityFunction.
    // Lucene94 always writes both encoding and similarity bytes (even if dim=0).
    output->writeVInt(fi->getVectorDimension());
    output->writeByte(static_cast<uint8_t>(0));  // BYTE encoding ordinal (0)
    output->writeByte(static_cast<uint8_t>(0));  // EUCLIDEAN similarity ordinal
  }

  CodecUtil::writeFooter(*output);
  output->close();
}

}  // namespace lucene::codecs::lucene94
