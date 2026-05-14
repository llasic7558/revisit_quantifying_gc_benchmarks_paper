// C++ port of org.apache.lucene.codecs.lucene95.Lucene95Codec (read-side).
// Phase 2 Task 24.

#include "Lucene95Codec.hpp"

#include <stdexcept>
#include <memory>

#include "../CompoundFormat.hpp"
#include "../FieldInfosFormat.hpp"
#include "../LiveDocsFormat.hpp"
#include "../NormsFormat.hpp"
#include "../PointsFormat.hpp"
#include "../PostingsFormat.hpp"
#include "../SegmentInfoFormat.hpp"
#include "../StoredFieldsFormat.hpp"
#include "../TermVectorsFormat.hpp"
#include "../lucene90/Lucene90CompoundFormat.hpp"
#include "../lucene90/Lucene90FieldInfosFormat.hpp"
#include "../lucene94/Lucene94FieldInfosFormat.hpp"
#include "../lucene90/Lucene90NormsFormat.hpp"
#include "../lucene90/Lucene90PostingsFormat.hpp"
#include "../lucene90/Lucene90SegmentInfoFormat.hpp"
#include "../lucene90/compressing/Lucene90CompressingStoredFieldsFormat.hpp"

namespace lucene::codecs::lucene95 {

// Stub TermVectorsFormat — Lucene95 term vectors not needed for Phase 2.
class StubTermVectorsFormat : public lucene::codecs::TermVectorsFormat {
 public:
  StubTermVectorsFormat() = default;
};

// Stub LiveDocsFormat.
class StubLiveDocsFormat : public lucene::codecs::LiveDocsFormat {
 public:
  StubLiveDocsFormat() = default;
};

// Stub PointsFormat.
class StubPointsFormat : public lucene::codecs::PointsFormat {
 public:
  StubPointsFormat() = default;
};

// PerFieldPostingsFormat — Lucene95 wraps Lucene90 postings format via
// PerFieldPostingsFormat.  For read purposes, we always return Lucene90PostingsFormat
// (the segment suffix "Lucene90_0" is handled by SegmentReadState).
class PerFieldPostingsFormat : public lucene::codecs::PostingsFormat {
 public:
  PerFieldPostingsFormat()
      : lucene::codecs::PostingsFormat("PerFieldPostings40"),
        lucene90_(std::make_shared<lucene::codecs::lucene90::Lucene90PostingsFormat>()) {}

  std::shared_ptr<lucene::codecs::FieldsProducer> fieldsProducer(
      const lucene::codecs::SegmentReadState& state) override {
    return lucene90_->fieldsProducer(state);
  }

 private:
  std::shared_ptr<lucene::codecs::lucene90::Lucene90PostingsFormat> lucene90_;
};

// ---------------------------------------------------------------------------
// Lucene95Codec
// ---------------------------------------------------------------------------

Lucene95Codec::Lucene95Codec()
    : lucene::codecs::Codec("Lucene95") {}

std::shared_ptr<lucene::codecs::PostingsFormat>
Lucene95Codec::postingsFormat() const {
  static auto fmt = std::make_shared<PerFieldPostingsFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::StoredFieldsFormat>
Lucene95Codec::storedFieldsFormat() const {
  // Lucene95 uses Lucene90CompressingStoredFieldsFormat BEST_SPEED
  // with default parameters: chunkSize=16384, maxDocsPerChunk=128, blockShift=10
  // The format name for BEST_SPEED is "Lucene90StoredFieldsFastData".
  static auto fmt = std::make_shared<
      lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsFormat>(
      "Lucene90StoredFieldsFastData",
      "",
      lucene::codecs::lucene90::compressing::CompressionMode::BEST_SPEED,
      /*chunkSize=*/16384,
      /*maxDocsPerChunk=*/128,
      /*blockShift=*/10);
  return fmt;
}

std::shared_ptr<lucene::codecs::TermVectorsFormat>
Lucene95Codec::termVectorsFormat() const {
  static auto fmt = std::make_shared<StubTermVectorsFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::FieldInfosFormat>
Lucene95Codec::fieldInfosFormat() const {
  // Lucene95 indexes use the "Lucene94FieldInfos" wire format for .fnm files.
  // Lucene94FieldInfosFormat handles the canonical Lucene94 format directly.
  // Lucene90FieldInfosFormat (with its peek logic) still works for both formats
  // and is kept available for backward-compat.
  static auto fmt = std::make_shared<lucene::codecs::lucene94::Lucene94FieldInfosFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::SegmentInfoFormat>
Lucene95Codec::segmentInfoFormat() const {
  static auto fmt = std::make_shared<lucene::codecs::lucene90::Lucene90SegmentInfoFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::NormsFormat>
Lucene95Codec::normsFormat() const {
  static auto fmt = std::make_shared<lucene::codecs::lucene90::Lucene90NormsFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::LiveDocsFormat>
Lucene95Codec::liveDocsFormat() const {
  static auto fmt = std::make_shared<StubLiveDocsFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::CompoundFormat>
Lucene95Codec::compoundFormat() const {
  static auto fmt = std::make_shared<lucene::codecs::lucene90::Lucene90CompoundFormat>();
  return fmt;
}

std::shared_ptr<lucene::codecs::PointsFormat>
Lucene95Codec::pointsFormat() const {
  static auto fmt = std::make_shared<StubPointsFormat>();
  return fmt;
}

}  // namespace lucene::codecs::lucene95
