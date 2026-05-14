// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FieldInfos.

#include "FieldInfos.hpp"

#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

namespace lucene::index {

// static
const FieldInfos FieldInfos::EMPTY{std::vector<FieldInfo>{}};

FieldInfos::FieldInfos(std::vector<FieldInfo> infos)
    : infos_(std::move(infos)) {
  // First pass: validate and build byName_ / byNumber_ maps.
  // We must determine the maximum field number to size byNumber_.
  int maxNumber = -1;
  for (const FieldInfo& fi : infos_) {
    if (fi.getFieldNumber() < 0) {
      throw std::invalid_argument(
          "illegal field number: " + std::to_string(fi.getFieldNumber()) +
          " for field " + fi.getName());
    }
    if (fi.getFieldNumber() > maxNumber) maxNumber = fi.getFieldNumber();
  }

  // Size byNumber_ (sparse; may have nullptr slots).
  if (maxNumber >= 0) {
    byNumber_.resize(static_cast<size_t>(maxNumber + 1), nullptr);
  }

  for (const FieldInfo& fi : infos_) {
    // Check duplicate number.
    if (byNumber_[static_cast<size_t>(fi.getFieldNumber())] != nullptr) {
      const FieldInfo* prev = byNumber_[static_cast<size_t>(fi.getFieldNumber())];
      throw std::invalid_argument(
          "duplicate field numbers: " + prev->getName() +
          " and " + fi.getName() +
          " have: " + std::to_string(fi.getFieldNumber()));
    }
    byNumber_[static_cast<size_t>(fi.getFieldNumber())] = &fi;

    // Check duplicate name.
    auto [it, inserted] = byName_.emplace(fi.getName(), &fi);
    if (!inserted) {
      const FieldInfo* prev = it->second;
      throw std::invalid_argument(
          "duplicate field names: " +
          std::to_string(prev->getFieldNumber()) + " and " +
          std::to_string(fi.getFieldNumber()) + " have: " + fi.getName());
    }
  }

  // Build ordered_ (ascending field-number order, skip nulls).
  for (const FieldInfo* fp : byNumber_) {
    if (fp != nullptr) ordered_.push_back(fp);
  }

  // Compute aggregate flags — matches Java FieldInfos constructor logic.
  for (const FieldInfo* fi : ordered_) {
    hasVectors_     |= fi->hasVectors();
    hasPostings_    |= fi->getIndexOptions() != IndexOptions::NONE;
    hasProx_        |= fi->getIndexOptions() >= IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;
    hasFreq_        |= fi->getIndexOptions() != IndexOptions::DOCS;
    hasOffsets_     |= fi->getIndexOptions() >=
                       IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
    hasNorms_       |= fi->hasNorms();
    hasDocValues_   |= fi->getDocValuesType() != DocValuesType::NONE;
    hasPayloads_    |= fi->hasPayloads();
    hasPointValues_ |= fi->getPointDimensionCount() != 0;
    hasVectorValues_|= fi->getVectorDimension() != 0;
  }
}

const FieldInfo* FieldInfos::fieldInfo(const std::string& name) const {
  auto it = byName_.find(name);
  if (it == byName_.end()) return nullptr;
  return it->second;
}

const FieldInfo* FieldInfos::fieldInfo(int number) const {
  if (number < 0) {
    throw std::invalid_argument("Illegal field number: " +
                                std::to_string(number));
  }
  if (static_cast<size_t>(number) >= byNumber_.size()) return nullptr;
  return byNumber_[static_cast<size_t>(number)];
}

// =============================================================================
// FieldInfos::Builder
// =============================================================================

FieldInfo* FieldInfos::Builder::getOrAdd(
    const std::string& name,
    IndexOptions indexOptions,
    bool storeTermVector,
    bool omitNorms,
    bool storePayloads,
    DocValuesType docValuesType,
    int pointDimensionCount,
    int pointIndexDimensionCount,
    int pointNumBytes,
    int vectorDimension) {
  auto it = byName_.find(name);
  if (it != byName_.end()) {
    return &it->second;
  }
  int fieldNumber = nextFieldNumber_++;
  FieldInfo fi(name, fieldNumber, storeTermVector, omitNorms, storePayloads,
               indexOptions, docValuesType, /*dvGen=*/-1,
               /*attributes=*/{},
               pointDimensionCount, pointIndexDimensionCount, pointNumBytes,
               vectorDimension);
  auto [ins, ok] = byName_.emplace(name, std::move(fi));
  (void)ok;
  return &ins->second;
}

FieldInfo* FieldInfos::Builder::add(const FieldInfo& fi) {
  auto it = byName_.find(fi.getName());
  if (it != byName_.end()) {
    return &it->second;
  }
  int fieldNumber = (fi.getFieldNumber() >= 0) ? fi.getFieldNumber() : nextFieldNumber_;
  if (fieldNumber >= nextFieldNumber_) nextFieldNumber_ = fieldNumber + 1;
  // Clone with the resolved field number
  FieldInfo clone(fi.getName(), fieldNumber, fi.hasVectors(), fi.omitsNorms(),
                  fi.hasPayloads(), fi.getIndexOptions(), fi.getDocValuesType(),
                  fi.getDocValuesGen(), fi.attributes(),
                  fi.getPointDimensionCount(), fi.getPointIndexDimensionCount(),
                  fi.getPointNumBytes(), fi.getVectorDimension(),
                  fi.isSoftDeletesField());
  auto [ins, ok] = byName_.emplace(fi.getName(), std::move(clone));
  (void)ok;
  return &ins->second;
}

FieldInfo* FieldInfos::Builder::get(const std::string& name) {
  auto it = byName_.find(name);
  if (it == byName_.end()) return nullptr;
  return &it->second;
}

FieldInfos FieldInfos::Builder::finish() const {
  std::vector<FieldInfo> infos;
  infos.reserve(byName_.size());
  for (const auto& kv : byName_) {
    infos.push_back(kv.second);
  }
  return FieldInfos(std::move(infos));
}

}  // namespace lucene::index
