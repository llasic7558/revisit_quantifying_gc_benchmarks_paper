// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90NormsProducer.

#include "Lucene90NormsProducer.hpp"

#include <cassert>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <exception>
#include <utility>

#include "../../CorruptIndexException.hpp"
#include "../../IOException.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/FieldInfos.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/NumericDocValues.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/BufferedChecksumIndexInput.hpp"
#include "../../store/ChecksumIndexInput.hpp"
#include "../../store/IndexInput.hpp"
#include "../../store/RandomAccessInput.hpp"
#include "../CodecUtil.hpp"
#include "../SegmentReadState.hpp"
#include "IndexedDISI.hpp"
#include "Lucene90NormsFormat.hpp"

namespace lucene::codecs::lucene90 {

// ============================================================================
// Dense NumericDocValues iterators
// ============================================================================

namespace {

/**
 * Base class for dense (every-doc) norm iterators.
 * Matches Java DenseNormsIterator: advance() just returns the target doc.
 */
class DenseNormsIterator : public lucene::index::NumericDocValues {
 public:
  explicit DenseNormsIterator(int maxDoc) : maxDoc_(maxDoc), doc_(-1) {}

  int docID() const override { return doc_; }

  int nextDoc() override { return advance(doc_ + 1); }

  int advance(int target) override {
    if (target >= maxDoc_) {
      doc_ = NO_MORE_DOCS;
    } else {
      doc_ = target;
    }
    return doc_;
  }

  bool advanceExact(int target) override {
    doc_ = target;
    return true;
  }

  int64_t cost() const override { return static_cast<int64_t>(maxDoc_); }

 protected:
  int maxDoc_;
  int doc_;
};

// ---- Constant norm (bytesPerNorm == 0, dense) ----

class ConstantDenseNormsIterator final : public DenseNormsIterator {
 public:
  ConstantDenseNormsIterator(int maxDoc, int64_t value)
      : DenseNormsIterator(maxDoc), value_(value) {}

  int64_t longValue() override { return value_; }

 private:
  int64_t value_;
};

// ---- 1-byte norm (dense) ----

class ByteDenseNormsIterator final : public DenseNormsIterator {
 public:
  ByteDenseNormsIterator(int maxDoc, std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : DenseNormsIterator(maxDoc), slice_(std::move(slice)) {}

  int64_t longValue() override {
    // Java: slice.readByte(doc) — unsigned byte as long.
    return static_cast<int64_t>(
        static_cast<uint8_t>(slice_->readByte(static_cast<int64_t>(doc_))));
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

// ---- 2-byte norm (dense) ----

class ShortDenseNormsIterator final : public DenseNormsIterator {
 public:
  ShortDenseNormsIterator(int maxDoc, std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : DenseNormsIterator(maxDoc), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return static_cast<int64_t>(
        slice_->readShort(static_cast<int64_t>(doc_) << 1));
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

// ---- 4-byte norm (dense) ----

class IntDenseNormsIterator final : public DenseNormsIterator {
 public:
  IntDenseNormsIterator(int maxDoc, std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : DenseNormsIterator(maxDoc), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return static_cast<int64_t>(
        slice_->readInt(static_cast<int64_t>(doc_) << 2));
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

// ---- 8-byte norm (dense) ----

class LongDenseNormsIterator final : public DenseNormsIterator {
 public:
  LongDenseNormsIterator(int maxDoc, std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : DenseNormsIterator(maxDoc), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return slice_->readLong(static_cast<int64_t>(doc_) << 3);
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

// ============================================================================
// Sparse NumericDocValues iterators (backed by IndexedDISI — stub)
// ============================================================================

/**
 * Base class for sparse norm iterators.
 * Delegates navigation to an IndexedDISI instance.
 * IndexedDISI is stubbed and throws on construction for DaCapo workloads.
 */
class SparseNormsIterator : public lucene::index::NumericDocValues {
 public:
  explicit SparseNormsIterator(
      std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi)
      : disi_(std::move(disi)) {}

  int docID() const override { return disi_->docID(); }
  int nextDoc() override { return disi_->nextDoc(); }
  int advance(int target) override { return disi_->advance(target); }
  bool advanceExact(int target) override { return disi_->advanceExact(target); }
  int64_t cost() const override { return disi_->cost(); }

 protected:
  std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi_;
};

class ConstantSparseNormsIterator final : public SparseNormsIterator {
 public:
  ConstantSparseNormsIterator(
      std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi,
      int64_t value)
      : SparseNormsIterator(std::move(disi)), value_(value) {}

  int64_t longValue() override { return value_; }

 private:
  int64_t value_;
};

class ByteSparseNormsIterator final : public SparseNormsIterator {
 public:
  ByteSparseNormsIterator(std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi,
                          std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : SparseNormsIterator(std::move(disi)), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return static_cast<int64_t>(
        static_cast<uint8_t>(slice_->readByte(static_cast<int64_t>(disi_->index()))));
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

class ShortSparseNormsIterator final : public SparseNormsIterator {
 public:
  ShortSparseNormsIterator(std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi,
                           std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : SparseNormsIterator(std::move(disi)), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return static_cast<int64_t>(
        slice_->readShort(static_cast<int64_t>(disi_->index()) << 1));
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

class IntSparseNormsIterator final : public SparseNormsIterator {
 public:
  IntSparseNormsIterator(std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi,
                         std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : SparseNormsIterator(std::move(disi)), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return static_cast<int64_t>(
        slice_->readInt(static_cast<int64_t>(disi_->index()) << 2));
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

class LongSparseNormsIterator final : public SparseNormsIterator {
 public:
  LongSparseNormsIterator(std::shared_ptr<lucene::codecs::lucene90::IndexedDISI> disi,
                          std::shared_ptr<lucene::store::RandomAccessInput> slice)
      : SparseNormsIterator(std::move(disi)), slice_(std::move(slice)) {}

  int64_t longValue() override {
    return slice_->readLong(static_cast<int64_t>(disi_->index()) << 3);
  }

 private:
  std::shared_ptr<lucene::store::RandomAccessInput> slice_;
};

// ============================================================================
// Empty NumericDocValues (docsWithFieldOffset == -2)
// ============================================================================

class EmptyNumericDocValues final : public lucene::index::NumericDocValues {
 public:
  int docID() const override { return doc_; }
  int nextDoc() override { return doc_ = NO_MORE_DOCS; }
  int advance(int /*target*/) override { return doc_ = NO_MORE_DOCS; }
  bool advanceExact(int /*target*/) override { return false; }
  int64_t cost() const override { return 0; }
  int64_t longValue() override {
    throw lucene::IllegalStateException("EmptyNumericDocValues: no value");
  }

 private:
  int doc_ = -1;
};

}  // namespace

// ============================================================================
// Lucene90NormsProducer implementation
// ============================================================================

Lucene90NormsProducer::Lucene90NormsProducer(
    const lucene::codecs::SegmentReadState& state,
    const std::string& dataCodec,
    const std::string& dataExtension,
    const std::string& metaCodec,
    const std::string& metaExtension)
    : maxDoc_(state.segmentInfo->maxDoc()) {

  // --- Read metadata (.nvm) ---
  std::string metaName = lucene::index::IndexFileNames::segmentFileName(
      state.segmentInfo->getName(), state.segmentSuffix, metaExtension);

  int version = -1;
  {
    auto metaIn = state.directory->openChecksumInput(metaName,
                                                      lucene::store::IOContext{});
    std::exception_ptr priorE;
    try {
      version = lucene::codecs::CodecUtil::checkIndexHeader(
          *metaIn, metaCodec,
          Lucene90NormsFormat::VERSION_START,
          Lucene90NormsFormat::VERSION_CURRENT,
          state.segmentInfo->getId().data(),
          state.segmentSuffix);
      readFields(*metaIn, *state.fieldInfos);
    } catch (...) {
      priorE = std::current_exception();
    }
    lucene::codecs::CodecUtil::checkFooter(*metaIn, priorE);
  }

  // --- Open data (.nvd) ---
  std::string dataName = lucene::index::IndexFileNames::segmentFileName(
      state.segmentInfo->getName(), state.segmentSuffix, dataExtension);

  data_ = state.directory->openInput(dataName, state.context);

  bool success = false;
  try {
    int version2 = lucene::codecs::CodecUtil::checkIndexHeader(
        *data_, dataCodec,
        Lucene90NormsFormat::VERSION_START,
        Lucene90NormsFormat::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    if (version != version2) {
      throw lucene::CorruptIndexException(
          "Format versions mismatch: meta=" + std::to_string(version) +
          ", data=" + std::to_string(version2));
    }

    // Verify footer structure (cheap: just checks magic + algorithm id).
    lucene::codecs::CodecUtil::retrieveChecksum(*data_);

    success = true;
  } catch (...) {
    if (!success) {
      // data_ already captured; let destructor close it if needed.
      // Re-throw to propagate to caller.
      data_.reset();
      throw;
    }
  }
}

Lucene90NormsProducer::~Lucene90NormsProducer() {
  // close() may have already released data_.
  if (data_) {
    try { data_->close(); } catch (...) {}
    data_.reset();
  }
}

void Lucene90NormsProducer::readFields(lucene::store::IndexInput& meta,
                                       const lucene::index::FieldInfos& infos) {
  for (int fieldNumber = meta.readInt(); fieldNumber != -1;
       fieldNumber = meta.readInt()) {

    const lucene::index::FieldInfo* info = infos.fieldInfo(fieldNumber);
    if (info == nullptr) {
      throw lucene::CorruptIndexException(
          "Invalid field number: " + std::to_string(fieldNumber));
    }
    if (!info->hasNorms()) {
      throw lucene::CorruptIndexException(
          "Invalid field (no norms): " + info->getName());
    }

    NormsEntry entry;
    entry.docsWithFieldOffset  = meta.readLong();
    entry.docsWithFieldLength  = meta.readLong();
    entry.jumpTableEntryCount  = meta.readShort();
    entry.denseRankPower       = static_cast<int8_t>(meta.readByte());
    entry.numDocsWithField     = meta.readInt();
    entry.bytesPerNorm         = static_cast<int8_t>(meta.readByte());

    switch (entry.bytesPerNorm) {
      case 0: case 1: case 2: case 4: case 8:
        break;
      default:
        throw lucene::CorruptIndexException(
            "Invalid bytesPerNorm: " + std::to_string(entry.bytesPerNorm) +
            " for field " + info->getName());
    }

    entry.normsOffset = meta.readLong();
    norms_[info->getFieldNumber()] = entry;
  }
}

std::shared_ptr<lucene::index::NumericDocValues> Lucene90NormsProducer::getNorms(
    const lucene::index::FieldInfo& field) {

  auto it = norms_.find(field.getFieldNumber());
  if (it == norms_.end()) {
    throw std::out_of_range(
        "Lucene90NormsProducer: no norms entry for field " + field.getName());
  }
  const NormsEntry& entry = it->second;

  // Empty: no documents have norms for this field.
  if (entry.docsWithFieldOffset == -2) {
    return std::make_shared<EmptyNumericDocValues>();
  }

  // Dense: every document has a norm.
  if (entry.docsWithFieldOffset == -1) {
    if (entry.bytesPerNorm == 0) {
      return std::make_shared<ConstantDenseNormsIterator>(maxDoc_, entry.normsOffset);
    }
    auto slice = data_->randomAccessSlice(
        entry.normsOffset,
        static_cast<int64_t>(entry.numDocsWithField) *
            static_cast<int64_t>(entry.bytesPerNorm));
    switch (entry.bytesPerNorm) {
      case 1: return std::make_shared<ByteDenseNormsIterator>(maxDoc_, std::move(slice));
      case 2: return std::make_shared<ShortDenseNormsIterator>(maxDoc_, std::move(slice));
      case 4: return std::make_shared<IntDenseNormsIterator>(maxDoc_, std::move(slice));
      case 8: return std::make_shared<LongDenseNormsIterator>(maxDoc_, std::move(slice));
      default:
        throw lucene::CorruptIndexException("Unexpected bytesPerNorm: " +
                                             std::to_string(entry.bytesPerNorm));
    }
  }

  // Sparse: only some documents have norms. Requires IndexedDISI.
  // IndexedDISI is stubbed — will throw std::runtime_error.
  auto disiInput = IndexedDISI::createBlockSlice(
      data_, "docs",
      entry.docsWithFieldOffset,
      entry.docsWithFieldLength,
      entry.jumpTableEntryCount);
  auto disiJumpTable = IndexedDISI::createJumpTable(
      data_,
      entry.docsWithFieldOffset,
      entry.docsWithFieldLength,
      entry.jumpTableEntryCount);
  auto disi = std::make_shared<IndexedDISI>(
      disiInput, disiJumpTable,
      entry.jumpTableEntryCount,
      entry.denseRankPower,
      entry.numDocsWithField);

  if (entry.bytesPerNorm == 0) {
    return std::make_shared<ConstantSparseNormsIterator>(std::move(disi),
                                                          entry.normsOffset);
  }
  auto slice = data_->randomAccessSlice(
      entry.normsOffset,
      static_cast<int64_t>(entry.numDocsWithField) *
          static_cast<int64_t>(entry.bytesPerNorm));
  switch (entry.bytesPerNorm) {
    case 1: return std::make_shared<ByteSparseNormsIterator>(std::move(disi), std::move(slice));
    case 2: return std::make_shared<ShortSparseNormsIterator>(std::move(disi), std::move(slice));
    case 4: return std::make_shared<IntSparseNormsIterator>(std::move(disi), std::move(slice));
    case 8: return std::make_shared<LongSparseNormsIterator>(std::move(disi), std::move(slice));
    default:
      throw lucene::CorruptIndexException("Unexpected bytesPerNorm: " +
                                           std::to_string(entry.bytesPerNorm));
  }
}

void Lucene90NormsProducer::checkIntegrity() {
  lucene::codecs::CodecUtil::checksumEntireFile(*data_);
}

void Lucene90NormsProducer::close() {
  if (data_) {
    data_->close();
    data_.reset();
  }
}

}  // namespace lucene::codecs::lucene90
