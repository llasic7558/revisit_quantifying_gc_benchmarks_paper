#include "NormValuesWriter.hpp"

#include <stdexcept>
#include <memory>
#include <utility>

#include "FieldInfo.hpp"
#include "NumericDocValues.hpp"
#include "../codecs/NormsConsumer.hpp"
#include "../codecs/NormsProducer.hpp"
#include "../codecs/SegmentWriteState.hpp"
#include "../util/Counter.hpp"
#include "../DocIdSetIterator.hpp"

namespace lucene::index {

// ============================================================================
// In-memory NormsProducer shim for flushing
// ============================================================================

namespace {

class BufferedNormsProducer : public lucene::codecs::NormsProducer {
 public:
  explicit BufferedNormsProducer(const std::vector<int64_t>& values, const FieldInfo& fieldInfo)
      : values_(values), fieldInfo_(fieldInfo) {}

  std::shared_ptr<NumericDocValues> getNorms(const FieldInfo& field) override {
    if (field.getFieldNumber() != fieldInfo_.getFieldNumber()) {
      throw std::runtime_error("Wrong field: expected " + fieldInfo_.getName() + " but got " +
                               field.getName());
    }
    return std::make_shared<BufferedNorms>(values_);
  }

  void checkIntegrity() override {}
  void close() override {}

 private:
  class BufferedNorms : public NumericDocValues {
   public:
    explicit BufferedNorms(const std::vector<int64_t>& values)
        : values_(values), doc_(-1) {}

    int docID() const override { return doc_; }

    int nextDoc() override {
      doc_++;
      if (doc_ >= static_cast<int>(values_.size())) {
        doc_ = DocIdSetIterator::NO_MORE_DOCS;
      }
      return doc_;
    }

    int advance(int target) override {
      doc_ = target;
      if (doc_ >= static_cast<int>(values_.size())) {
        doc_ = DocIdSetIterator::NO_MORE_DOCS;
      }
      return doc_;
    }

    bool advanceExact(int target) override {
      if (target >= static_cast<int>(values_.size())) {
        return false;
      }
      doc_ = target;
      return true;
    }

    int64_t cost() const override { return static_cast<int64_t>(values_.size()); }

    int64_t longValue() override {
      if (doc_ >= 0 && doc_ < static_cast<int>(values_.size())) {
        return values_[doc_];
      }
      return 0;
    }

   private:
    const std::vector<int64_t>& values_;
    int doc_;
  };

  const std::vector<int64_t>& values_;
  const FieldInfo& fieldInfo_;
};

}  // anonymous namespace

// ============================================================================
// NormValuesWriter implementation
// ============================================================================

NormValuesWriter::NormValuesWriter(const FieldInfo& fieldInfo,
                                   std::shared_ptr<lucene::util::Counter> bytesUsed)
    : fieldInfo_(fieldInfo), bytesUsed_(std::move(bytesUsed)) {
  if (bytesUsed_) {
    bytesUsed_->addAndGet(0);  // Track initial state
  }
}

NormValuesWriter::~NormValuesWriter() = default;

void NormValuesWriter::addValue(int32_t docID, int64_t value) {
  if (docID <= lastDocID_) {
    throw std::invalid_argument("Norm for \"" + fieldInfo_.getName() +
                                "\" appears more than once in this document "
                                "(only one value is allowed per field)");
  }

  // Grow values_ vector if needed
  if (docID >= static_cast<int32_t>(values_.size())) {
    values_.resize(docID + 1, 0);
  }

  values_[docID] = value;
  lastDocID_ = docID;

  // Update RAM usage tracking (simplified for Phase 5)
  if (bytesUsed_) {
    bytesUsed_->addAndGet(sizeof(int64_t));
  }
}

void NormValuesWriter::finish(int32_t /* maxDoc */) {
  // Java version is a no-op. We do the same.
}

void NormValuesWriter::flush(lucene::codecs::SegmentWriteState& /* state */,
                              lucene::codecs::NormsConsumer& normsConsumer) {
  // Create in-memory NormsProducer shim
  auto producer = std::make_shared<BufferedNormsProducer>(values_, fieldInfo_);

  // Call normsConsumer.addNormsField(fieldInfo_, producer)
  normsConsumer.addNormsField(fieldInfo_, producer);
}

}  // namespace lucene::index
