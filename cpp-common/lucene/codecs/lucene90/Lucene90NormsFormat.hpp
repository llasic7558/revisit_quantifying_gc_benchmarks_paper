#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90NormsFormat.
//
// Lucene 9.0 score-normalization format.
// Encodes per-document field-length norms as packed bytes (0, 1, 2, 4, or 8
// bytes per value depending on the value range in the segment).
//
// Files:
//   .nvd — norm data  (packed bytes, possibly gapped for sparse fields)
//   .nvm — norm metadata (per-field: encoding, offsets, sizes)
//
// Read-side:  normsProducer() → Lucene90NormsProducer  (this task)
// Write-side: normsConsumer() → Lucene90NormsConsumer  (deferred Phase 4)

#include <memory>
#include <string>

#include "../NormsFormat.hpp"

namespace lucene::codecs {
struct SegmentReadState;
class NormsProducer;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene90 {

class Lucene90NormsFormat : public lucene::codecs::NormsFormat {
 public:
  // -------------------------------------------------------------------------
  // Format constants
  // -------------------------------------------------------------------------

  static constexpr const char* DATA_CODEC       = "Lucene90NormsData";
  static constexpr const char* DATA_EXTENSION   = "nvd";
  static constexpr const char* METADATA_CODEC   = "Lucene90NormsMetadata";
  static constexpr const char* METADATA_EXTENSION = "nvm";
  static constexpr int VERSION_START   = 0;
  static constexpr int VERSION_CURRENT = VERSION_START;

  // -------------------------------------------------------------------------
  // Construction
  // -------------------------------------------------------------------------

  Lucene90NormsFormat() = default;
  ~Lucene90NormsFormat() override = default;

  // -------------------------------------------------------------------------
  // NormsFormat interface
  // -------------------------------------------------------------------------

  /**
   * Returns a NormsProducer to read norms from the segment.
   * Opens .nvm (metadata) and .nvd (data) files on construction.
   */
  std::shared_ptr<lucene::codecs::NormsProducer> normsProducer(
      const lucene::codecs::SegmentReadState& state) override;

  // normsConsumer() deferred to Phase 4.
};

}  // namespace lucene::codecs::lucene90
