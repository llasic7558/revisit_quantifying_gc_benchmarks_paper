#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90PostingsFormat.
// Lucene 5.0 postings format: packed-integer blocks for fast decode.
//
// Phase 2 Task 14 scope:
//   - Constants (extensions, codec names, BLOCK_SIZE, version, skip levels)
//   - fieldsProducer() STUB — throws until BlockTreeTermsReader (Task 17)
//   - fieldsConsumer() STUB — deferred to Phase 4 (write side)
//
// TODO(Phase 2 Task 17): wire fieldsProducer → BlockTreeTermsReader.
// TODO(Phase 4): implement fieldsConsumer (write side).

#include <memory>
#include <string>
#include <stdexcept>

#include "../PostingsFormat.hpp"
#include "ForUtil.hpp"

namespace lucene::codecs {
struct SegmentReadState;
class FieldsProducer;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene90 {

/**
 * Lucene 5.0 / Lucene90 postings format.
 *
 * Encodes postings (doc ids, frequencies, positions, payloads, offsets) as
 * packed 128-integer blocks for fast decode.  The term dictionary uses a
 * block tree FST structure (BlockTreeTermsReader, Task 17).
 *
 * @lucene.experimental
 */
class Lucene90PostingsFormat : public lucene::codecs::PostingsFormat {
 public:
  // -------------------------------------------------------------------------
  // File-extension constants
  // -------------------------------------------------------------------------

  /** .doc — doc ids, frequencies, and skip data. */
  static constexpr const char* DOC_EXTENSION = "doc";

  /** .pos — positions. */
  static constexpr const char* POS_EXTENSION = "pos";

  /** .pay — payloads and offsets. */
  static constexpr const char* PAY_EXTENSION = "pay";

  // -------------------------------------------------------------------------
  // Block size
  // -------------------------------------------------------------------------

  /** Number of doc ids / positions encoded in one packed block. */
  static constexpr int BLOCK_SIZE = ForUtil::BLOCK_SIZE;

  // -------------------------------------------------------------------------
  // Skip-list depth
  // -------------------------------------------------------------------------

  /**
   * Maximum number of skip levels.  Smaller values give slightly smaller
   * indexes at the cost of slower skipping on large posting lists.
   */
  static constexpr int MAX_SKIP_LEVELS = 10;

  // -------------------------------------------------------------------------
  // Codec header names
  // -------------------------------------------------------------------------

  static constexpr const char* TERMS_CODEC = "Lucene90PostingsWriterTerms";
  static constexpr const char* DOC_CODEC   = "Lucene90PostingsWriterDoc";
  static constexpr const char* POS_CODEC   = "Lucene90PostingsWriterPos";
  static constexpr const char* PAY_CODEC   = "Lucene90PostingsWriterPay";

  // -------------------------------------------------------------------------
  // Version
  // -------------------------------------------------------------------------

  static constexpr int VERSION_START   = 0;
  static constexpr int VERSION_CURRENT = VERSION_START;

  // -------------------------------------------------------------------------
  // Construction
  // -------------------------------------------------------------------------

  /** Create Lucene90PostingsFormat with default min/max block sizes. */
  Lucene90PostingsFormat();

  /**
   * Create Lucene90PostingsFormat with explicit block-size bounds for the
   * block-tree term dictionary.
   *
   * @param minTermBlockSize minimum terms per leaf block (must be ≥ 2)
   * @param maxTermBlockSize maximum terms per leaf block (must be > minTermBlockSize)
   */
  Lucene90PostingsFormat(int minTermBlockSize, int maxTermBlockSize);

  ~Lucene90PostingsFormat() override = default;

  // -------------------------------------------------------------------------
  // PostingsFormat interface
  // -------------------------------------------------------------------------

  /**
   * Returns a FieldsProducer for the given segment.
   *
   * NOTE: stubbed until Task 17 wires in BlockTreeTermsReader.
   * @throws std::runtime_error always (Task 17 pending)
   */
  std::shared_ptr<lucene::codecs::FieldsProducer> fieldsProducer(
      const lucene::codecs::SegmentReadState& state) override;

  // fieldsConsumer deferred to Phase 4 (write side).

  // Accessors (used by BlockTreeTermsWriter in Phase 4).
  int getMinTermBlockSize() const { return minTermBlockSize_; }
  int getMaxTermBlockSize() const { return maxTermBlockSize_; }

 private:
  // Stored for use by fieldsConsumer (Phase 4) and BlockTreeTermsReader (Task 17).
  int minTermBlockSize_;
  int maxTermBlockSize_;
};

}  // namespace lucene::codecs::lucene90
