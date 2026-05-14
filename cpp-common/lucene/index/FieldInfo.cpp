// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FieldInfo.

#include "FieldInfo.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace lucene::index {

FieldInfo::FieldInfo(std::string fieldName,
                     int fieldNumber,
                     bool storeTermVector,
                     bool omitNorms,
                     bool storePayloads,
                     IndexOptions indexOptions,
                     DocValuesType docValuesType,
                     int64_t dvGen,
                     std::map<std::string, std::string> attributes,
                     int pointDimensionCount,
                     int pointIndexDimensionCount,
                     int pointNumBytes,
                     int vectorDimension,
                     bool softDeletesField)
    : name_(std::move(fieldName)),
      number_(fieldNumber),
      indexOptions_(indexOptions),
      docValuesType_(docValuesType),
      dvGen_(dvGen),
      pointDimensionCount_(pointDimensionCount),
      pointIndexDimensionCount_(pointIndexDimensionCount),
      pointNumBytes_(pointNumBytes),
      vectorDimension_(vectorDimension),
      softDeletesField_(softDeletesField),
      attributes_(std::move(attributes)) {
  // Apply the same Java logic: for non-indexed fields, zero out posting flags.
  if (indexOptions_ != IndexOptions::NONE) {
    storeTermVector_ = storeTermVector;
    storePayloads_   = storePayloads;
    omitNorms_       = omitNorms;
  } else {
    storeTermVector_ = false;
    storePayloads_   = false;
    omitNorms_       = false;
  }
  checkConsistency();
}

void FieldInfo::checkConsistency() const {
  // Cannot store payloads unless positions are indexed.
  if (indexOptions_ != IndexOptions::NONE) {
    if (storePayloads_ &&
        indexOptions_ < IndexOptions::DOCS_AND_FREQS_AND_POSITIONS) {
      throw std::invalid_argument(
          "indexed field '" + name_ +
          "' cannot have payloads without positions");
    }
  } else {
    if (storeTermVector_) {
      throw std::invalid_argument(
          "non-indexed field '" + name_ + "' cannot store term vectors");
    }
    if (storePayloads_) {
      throw std::invalid_argument(
          "non-indexed field '" + name_ + "' cannot store payloads");
    }
    if (omitNorms_) {
      throw std::invalid_argument(
          "non-indexed field '" + name_ + "' cannot omit norms");
    }
  }

  if (dvGen_ != -1 && docValuesType_ == DocValuesType::NONE) {
    throw std::invalid_argument(
        "field '" + name_ +
        "' cannot have a docvalues update generation without having docvalues");
  }

  if (pointDimensionCount_ < 0) {
    throw std::invalid_argument(
        "pointDimensionCount must be >= 0; got " +
        std::to_string(pointDimensionCount_) + " (field: '" + name_ + "')");
  }
  if (pointIndexDimensionCount_ < 0) {
    throw std::invalid_argument(
        "pointIndexDimensionCount must be >= 0; got " +
        std::to_string(pointIndexDimensionCount_) + " (field: '" + name_ + "')");
  }
  if (pointNumBytes_ < 0) {
    throw std::invalid_argument(
        "pointNumBytes must be >= 0; got " +
        std::to_string(pointNumBytes_) + " (field: '" + name_ + "')");
  }
  if (pointDimensionCount_ != 0 && pointNumBytes_ == 0) {
    throw std::invalid_argument(
        "pointNumBytes must be > 0 when pointDimensionCount=" +
        std::to_string(pointDimensionCount_) + " (field: '" + name_ + "')");
  }
  if (pointIndexDimensionCount_ != 0 && pointDimensionCount_ == 0) {
    throw std::invalid_argument(
        "pointIndexDimensionCount must be 0 when pointDimensionCount=0"
        " (field: '" + name_ + "')");
  }
  if (pointNumBytes_ != 0 && pointDimensionCount_ == 0) {
    throw std::invalid_argument(
        "pointDimensionCount must be > 0 when pointNumBytes=" +
        std::to_string(pointNumBytes_) + " (field: '" + name_ + "')");
  }

  if (vectorDimension_ < 0) {
    throw std::invalid_argument(
        "vectorDimension must be >=0; got " +
        std::to_string(vectorDimension_) + " (field: '" + name_ + "')");
  }
}

}  // namespace lucene::index
