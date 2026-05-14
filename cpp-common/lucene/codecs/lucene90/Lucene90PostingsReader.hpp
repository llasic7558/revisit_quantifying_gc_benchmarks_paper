#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90PostingsReader.
// Concrete postings reader for the Lucene90 block postings format.
//
// Phase 2 Task 14: ctor, init, newTermState, decodeTerm, checkIntegrity, close.
// Phase 2 Task 15: postings() / impacts() wired to BlockDocsEnum / EverythingEnum.

#include <cstdint>
#include <memory>

#include "../PostingsReaderBase.hpp"
#include "../../index/PostingsEnum.hpp"

namespace lucene::store {
class IndexInput;
class DataInput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
}  // namespace lucene::index

namespace lucene::codecs {
struct SegmentReadState;
class BlockTermState;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene90 {

/**
 * Concrete postings reader for the Lucene90 packed-integer block format.
 *
 * Opens .doc (always), .pos (when any field has positions), and .pay
 * (when any field has payloads or offsets) files in the ctor.
 *
 * @lucene.experimental
 */
class Lucene90PostingsReader : public lucene::codecs::PostingsReaderBase {
 public:
  /**
   * Open the postings files for the given segment.
   *
   * @throws lucene::IOException on I/O error
   * @throws lucene::CorruptIndexException on bad file header
   */
  explicit Lucene90PostingsReader(const lucene::codecs::SegmentReadState& state);

  ~Lucene90PostingsReader() override;

  // -------------------------------------------------------------------------
  // PostingsReaderBase interface
  // -------------------------------------------------------------------------

  /**
   * Verify that the postings format version in the terms-dict header
   * matches what we were built against, and that BLOCK_SIZE is consistent.
   */
  void init(lucene::store::IndexInput& termsIn,
            const lucene::codecs::SegmentReadState& state) override;

  /** Allocate a fresh IntBlockTermState. */
  std::unique_ptr<lucene::codecs::BlockTermState> newTermState() override;

  /** Decode term metadata from the block-tree terms-dict payload. */
  void decodeTerm(lucene::store::DataInput& in,
                  const lucene::index::FieldInfo& fieldInfo,
                  lucene::codecs::BlockTermState& state,
                  bool absolute) override;

  /**
   * Return a PostingsEnum for the given term.
   *
   * Dispatches to BlockDocsEnum (no positions needed) or EverythingEnum
   * (positions, offsets, payloads), re-using `reuse` when the type matches.
   *
   * @param reuse  may be nullptr; if same type and compatible field, is reset
   *               in-place to avoid allocation.
   * @param flags  PostingsEnum flags (NONE, FREQS, POSITIONS, OFFSETS, ALL).
   */
  std::unique_ptr<::lucene::index::PostingsEnum> postings(
      const lucene::index::FieldInfo& fieldInfo,
      lucene::codecs::BlockTermState& state,
      ::lucene::index::PostingsEnum* reuse,
      int flags);

  /**
   * Return an ImpactsEnum for the given term.
   *
   * For Phase 2 / DaCapo: delegates to postings() (no BlockMaxWAND).
   */
  std::unique_ptr<::lucene::index::PostingsEnum> impacts(
      const lucene::index::FieldInfo& fieldInfo,
      lucene::codecs::BlockTermState& state,
      int flags);

  /** Validate the checksum footers of .doc / .pos / .pay files. */
  void checkIntegrity() override;

  /** Close all open IndexInput handles. */
  void close() override;

  // -------------------------------------------------------------------------
  // Static utilities (used by BlockDocsEnum / EverythingEnum in Task 15)
  // -------------------------------------------------------------------------

  /**
   * Decode a block of VInt-encoded (doc, freq?) pairs.
   *
   * @param docIn        source stream
   * @param docBuffer    output delta-coded doc ids  (length >= num)
   * @param freqBuffer   output term frequencies      (length >= num)
   * @param num          number of values to read
   * @param indexHasFreq true when the field stores per-doc frequencies
   */
  static void readVIntBlock(lucene::store::IndexInput& docIn,
                            int64_t* docBuffer,
                            int64_t* freqBuffer,
                            int num,
                            bool indexHasFreq);

  /** Prefix-sum of count values starting at base. */
  static void prefixSum(int64_t* buffer, int count, int64_t base);

  /**
   * Return the first index i in [from, BLOCK_SIZE) such that buffer[i] >= target,
   * or BLOCK_SIZE if no such index exists.
   */
  static int findFirstGreater(const int64_t* buffer, int target, int from);

  // -------------------------------------------------------------------------
  // Format constants (mirrors Lucene90PostingsFormat statics)
  // -------------------------------------------------------------------------

  static constexpr int VERSION_START   = 0;
  static constexpr int VERSION_CURRENT = VERSION_START;

 private:
  // File handles.  posIn_ and payIn_ are nullptr when not needed.
  std::shared_ptr<lucene::store::IndexInput> docIn_;
  std::shared_ptr<lucene::store::IndexInput> posIn_;
  std::shared_ptr<lucene::store::IndexInput> payIn_;

  int version_{VERSION_CURRENT};
};

}  // namespace lucene::codecs::lucene90
