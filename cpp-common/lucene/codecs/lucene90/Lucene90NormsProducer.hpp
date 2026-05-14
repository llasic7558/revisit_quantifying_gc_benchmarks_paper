#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90NormsProducer.
//
// Reads per-document norms (score normalization values) from .nvm + .nvd files.
//
// Per-field encoding is determined at write time; three cases exist:
//   bytesPerNorm == 0: all docs share a constant norm stored in the metadata.
//   bytesPerNorm > 0 && docsWithFieldOffset == -1: every doc has a norm (dense).
//   bytesPerNorm > 0 && docsWithFieldOffset >= 0: sparse — only some docs have
//       norms, stored using IndexedDISI for the doc-id set.
//       (Sparse path is stubbed; IndexedDISI deferred to Task 24.)
//
// Phase 2 Task 20: full read-side implementation (dense + constant paths).
// Sparse path throws at runtime via IndexedDISI stub.

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <stdexcept>

#include "../NormsProducer.hpp"

namespace lucene::store {
class IndexInput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs {
struct SegmentReadState;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene90 {

// ============================================================================
// NormsEntry — per-field metadata read from the .nvm file
// ============================================================================

struct NormsEntry {
  /**
   * docsWithFieldOffset:
   *   -2 → empty (no documents have a norm for this field)
   *   -1 → dense (every document has a norm)
   *   >= 0 → offset in .nvd to the IndexedDISI block
   */
  int64_t docsWithFieldOffset = 0;
  int64_t docsWithFieldLength = 0;

  /**
   * Number of documents that have a norm value.
   * For dense, this equals maxDoc.
   */
  int numDocsWithField = 0;

  /**
   * Number of bytes per norm value:
   *   0 → constant (normsOffset holds the single value)
   *   1, 2, 4, 8 → fixed-width packed in .nvd
   */
  int8_t bytesPerNorm = 0;

  /**
   * For bytesPerNorm == 0: the constant norm value.
   * For bytesPerNorm > 0: byte offset into .nvd where norm data begins.
   */
  int64_t normsOffset = 0;

  /** IndexedDISI jump-table parameters (used in sparse path). */
  int16_t jumpTableEntryCount = 0;
  int8_t  denseRankPower      = 0;
};

// ============================================================================
// Lucene90NormsProducer
// ============================================================================

class Lucene90NormsProducer : public lucene::codecs::NormsProducer {
 public:
  /**
   * Open the .nvm (metadata) and .nvd (data) files for the segment.
   *
   * @throws lucene::IOException on I/O error
   * @throws lucene::CorruptIndexException on bad file header or invalid field
   */
  Lucene90NormsProducer(const lucene::codecs::SegmentReadState& state,
                        const std::string& dataCodec,
                        const std::string& dataExtension,
                        const std::string& metaCodec,
                        const std::string& metaExtension);

  ~Lucene90NormsProducer() override;

  // -------------------------------------------------------------------------
  // NormsProducer interface
  // -------------------------------------------------------------------------

  /**
   * Returns a NumericDocValues iterator for the field's norm values.
   *
   * For dense fields (docsWithFieldOffset == -1):
   *   - bytesPerNorm == 0: constant iterator
   *   - bytesPerNorm 1/2/4/8: positional reads from a RandomAccessInput slice
   *
   * For sparse fields (docsWithFieldOffset >= 0):
   *   - Delegates to IndexedDISI (stubbed → throws at runtime).
   *
   * @throws std::out_of_range if field has no norms entry.
   */
  std::shared_ptr<lucene::index::NumericDocValues> getNorms(
      const lucene::index::FieldInfo& field) override;

  /** Verifies checksum of the .nvd data file. */
  void checkIntegrity() override;

  /** Closes the .nvd data file. */
  void close() override;

 private:
  // Metadata: field number → NormsEntry
  std::unordered_map<int, NormsEntry> norms_;

  // Data file (.nvd) — kept open for random-access slicing.
  std::shared_ptr<lucene::store::IndexInput> data_;

  // Maximum document ID + 1 for the segment.
  int maxDoc_;

  // Helpers
  void readFields(lucene::store::IndexInput& meta,
                  const lucene::index::FieldInfos& infos);
};

}  // namespace lucene::codecs::lucene90
