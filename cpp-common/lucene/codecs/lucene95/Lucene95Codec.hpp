#pragma once

// Minimal C++ port of org.apache.lucene.codecs.lucene95.Lucene95Codec.
//
// Lucene95Codec is the default codec for Lucene 9.5+ / 9.7.  It uses:
//   - Lucene90SegmentInfoFormat      (.si)
//   - Lucene90FieldInfosFormat       (.fnm)
//   - Lucene90CompressingStoredFieldsFormat  (.fdt/.fdx/.fdm)
//   - Lucene90NormsFormat            (.nvd/.nvm)
//   - Lucene90PostingsFormat (via PerFieldPostingsFormat wrapper)
//
// Phase 2 Task 24: read-side only.  Write side deferred to Phase 4.
//
// TermVectors, LiveDocs, Points, CompoundFormat: stub implementations
// (throw on use — not needed for read-only fixture walk).

#include <memory>
#include <string>

#include "../Codec.hpp"

namespace lucene::codecs {
class PostingsFormat;
class StoredFieldsFormat;
class TermVectorsFormat;
class FieldInfosFormat;
class SegmentInfoFormat;
class NormsFormat;
class LiveDocsFormat;
class CompoundFormat;
class PointsFormat;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene95 {

class Lucene95Codec : public lucene::codecs::Codec {
 public:
  Lucene95Codec();
  ~Lucene95Codec() override = default;

  std::shared_ptr<PostingsFormat>     postingsFormat()     const override;
  std::shared_ptr<StoredFieldsFormat> storedFieldsFormat() const override;
  std::shared_ptr<TermVectorsFormat>  termVectorsFormat()  const override;
  std::shared_ptr<FieldInfosFormat>   fieldInfosFormat()   const override;
  std::shared_ptr<SegmentInfoFormat>  segmentInfoFormat()  const override;
  std::shared_ptr<NormsFormat>        normsFormat()        const override;
  std::shared_ptr<LiveDocsFormat>     liveDocsFormat()     const override;
  std::shared_ptr<CompoundFormat>     compoundFormat()     const override;
  std::shared_ptr<PointsFormat>       pointsFormat()       const override;
};

}  // namespace lucene::codecs::lucene95
