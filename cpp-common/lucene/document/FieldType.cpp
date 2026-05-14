#include "FieldType.hpp"

#include "IOException.hpp"
#include "index/IndexableField.hpp"

namespace lucene::document {

FieldType::FieldType()
    : stored_(false),
      tokenized_(true),
      storeTermVectors_(false),
      storeTermVectorOffsets_(false),
      storeTermVectorPositions_(false),
      storeTermVectorPayloads_(false),
      omitNorms_(false),
      indexOptions_(lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS),
      docValuesType_(lucene::index::DocValuesType::NONE),
      frozen_(false) {}

FieldType::FieldType(const FieldType& other)
    : stored_(other.stored_),
      tokenized_(other.tokenized_),
      storeTermVectors_(other.storeTermVectors_),
      storeTermVectorOffsets_(other.storeTermVectorOffsets_),
      storeTermVectorPositions_(other.storeTermVectorPositions_),
      storeTermVectorPayloads_(other.storeTermVectorPayloads_),
      omitNorms_(other.omitNorms_),
      indexOptions_(other.indexOptions_),
      docValuesType_(other.docValuesType_),
      frozen_(false) {}

FieldType::FieldType(const lucene::index::IndexableFieldType& ref)
    : stored_(ref.stored()),
      tokenized_(ref.tokenized()),
      storeTermVectors_(ref.storeTermVectors()),
      storeTermVectorOffsets_(ref.storeTermVectorOffsets()),
      storeTermVectorPositions_(ref.storeTermVectorPositions()),
      storeTermVectorPayloads_(ref.storeTermVectorPayloads()),
      omitNorms_(ref.omitNorms()),
      indexOptions_(ref.indexOptions()),
      docValuesType_(ref.docValuesType()),
      frozen_(false) {}

void FieldType::checkIfFrozen() const {
  if (frozen_) {
    throw lucene::IllegalStateException(
        "this FieldType is already frozen and cannot be changed");
  }
}

void FieldType::freeze() { frozen_ = true; }

void FieldType::setStored(bool value) {
  checkIfFrozen();
  stored_ = value;
}

void FieldType::setTokenized(bool value) {
  checkIfFrozen();
  tokenized_ = value;
}

void FieldType::setStoreTermVectors(bool value) {
  checkIfFrozen();
  storeTermVectors_ = value;
}

void FieldType::setStoreTermVectorOffsets(bool value) {
  checkIfFrozen();
  storeTermVectorOffsets_ = value;
}

void FieldType::setStoreTermVectorPositions(bool value) {
  checkIfFrozen();
  storeTermVectorPositions_ = value;
}

void FieldType::setStoreTermVectorPayloads(bool value) {
  checkIfFrozen();
  storeTermVectorPayloads_ = value;
}

void FieldType::setOmitNorms(bool value) {
  checkIfFrozen();
  omitNorms_ = value;
}

void FieldType::setIndexOptions(lucene::index::IndexOptions value) {
  checkIfFrozen();
  indexOptions_ = value;
}

void FieldType::setDocValuesType(lucene::index::DocValuesType type) {
  checkIfFrozen();
  docValuesType_ = type;
}

}  // namespace lucene::document
