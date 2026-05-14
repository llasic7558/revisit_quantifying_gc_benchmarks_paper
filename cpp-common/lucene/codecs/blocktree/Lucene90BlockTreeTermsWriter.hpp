#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsWriter
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Concrete FieldsConsumer that writes the block-tree terms index and dictionary.
// Produces three files per segment:
//   .tim  — terms dictionary (blocks of sorted suffixes + per-term metadata)
//   .tip  — terms index (per-field FST mapping prefix → block file pointer)
//   .tmd  — terms metadata (per-field statistics + FST index start FP)
//
// Phase 4 Task 8.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>

#include "../FieldsConsumer.hpp"
#include "../SegmentWriteState.hpp"

// Forward declarations — full includes only in .cpp
namespace lucene::store {
class IndexOutput;
class DataOutput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
class FieldInfos;
class Fields;
}  // namespace lucene::index

namespace lucene::codecs {
class PostingsWriterBase;
class BlockTermState;
class NormsProducer;
}  // namespace lucene::codecs

namespace lucene::util::fst {
class FST;
}  // namespace lucene::util::fst

namespace lucene {
class BytesRef;
}  // namespace lucene

namespace lucene::codecs::blocktree {

/**
 * Writes the block-tree terms index (.tip), terms dictionary (.tim), and
 * terms metadata (.tmd) for a single segment.
 *
 * @lucene.experimental
 */
class Lucene90BlockTreeTermsWriter : public lucene::codecs::FieldsConsumer {
 public:
  // ---------------------------------------------------------------------------
  // Constants
  // ---------------------------------------------------------------------------

  static constexpr int DEFAULT_MIN_BLOCK_SIZE = 25;
  static constexpr int DEFAULT_MAX_BLOCK_SIZE = 48;

  // ---------------------------------------------------------------------------
  // Construction
  // ---------------------------------------------------------------------------

  /**
   * Open the three output files and write their codec headers.
   * @param state           current segment write state
   * @param postingsWriter  concrete postings writer (shared ownership)
   * @param minItemsInBlock minimum items per block (default 25)
   * @param maxItemsInBlock maximum items per block (default 48)
   */
  Lucene90BlockTreeTermsWriter(
      const lucene::codecs::SegmentWriteState& state,
      std::shared_ptr<lucene::codecs::PostingsWriterBase> postingsWriter,
      int minItemsInBlock,
      int maxItemsInBlock);

  ~Lucene90BlockTreeTermsWriter() override;

  // ---------------------------------------------------------------------------
  // FieldsConsumer interface
  // ---------------------------------------------------------------------------

  void write(std::shared_ptr<lucene::index::Fields> fields,
             std::shared_ptr<lucene::codecs::NormsProducer> norms) override;

  void close() override;

  // ---------------------------------------------------------------------------
  // Static helpers
  // ---------------------------------------------------------------------------

  /** Encode a block file pointer + flags into a vLong FST output. */
  static int64_t encodeOutput(int64_t fp, bool hasTerms, bool isFloor);

  /** Validate min/max block size settings; throws std::invalid_argument. */
  static void validateSettings(int minItemsInBlock, int maxItemsInBlock);

 private:
  // ---------------------------------------------------------------------------
  // Opaque nested types (fully defined in .cpp)
  // ---------------------------------------------------------------------------

  class PendingEntry;
  class PendingTerm;
  class PendingBlock;
  class StatsWriter;
  class TermsWriter;

  // ---------------------------------------------------------------------------
  // Fields (mirrors Java)
  // ---------------------------------------------------------------------------

  std::shared_ptr<lucene::store::IndexOutput> metaOut_;
  std::shared_ptr<lucene::store::IndexOutput> termsOut_;
  std::shared_ptr<lucene::store::IndexOutput> indexOut_;

  int32_t maxDoc_{0};
  int32_t minItemsInBlock_{0};
  int32_t maxItemsInBlock_{0};

  std::shared_ptr<lucene::codecs::PostingsWriterBase> postingsWriter_;
  std::shared_ptr<lucene::index::FieldInfos> fieldInfos_;

  // Per-field metadata blobs staged in memory (serialized to metaOut_ at close()).
  // Each blob is the byte-vector produced by TermsWriter::finish().
  std::vector<std::vector<uint8_t>> fieldMetaBlobs_;

  bool closed_{false};
};

}  // namespace lucene::codecs::blocktree
