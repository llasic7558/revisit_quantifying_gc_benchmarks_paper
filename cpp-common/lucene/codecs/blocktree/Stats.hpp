#pragma once

// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene90.blocktree.Stats
// (also structurally equivalent to backward_codecs blocktree Stats).
//
// Per-field terms-dictionary statistics returned by FieldReader::getStats().
// This is a value type: all counters are public, no encapsulation needed.
//
// Phase 2 Task 16.

#include <cstdint>
#include <string>
#include <vector>

namespace lucene::codecs::blocktree {

/**
 * Holds statistics for a single field's block-tree terms dictionary.
 *
 * @lucene.internal
 */
class Stats {
 public:
  // -------------------------------------------------------------------------
  // Construction
  // -------------------------------------------------------------------------

  /** Construct with segment and field names (stored for toString). */
  Stats(std::string segment, std::string field);

  // -------------------------------------------------------------------------
  // Fields
  // -------------------------------------------------------------------------

  /** Segment name. */
  const std::string segment;

  /** Field name. */
  const std::string field;

  /** Byte size of the index (FST). */
  int64_t indexNumBytes{0};

  /** Total number of terms in the field. */
  int64_t totalTermCount{0};

  /** Total number of bytes (sum of term lengths) across all terms. */
  int64_t totalTermBytes{0};

  /** Number of normal (non-floor) blocks in the terms file. */
  int32_t nonFloorBlockCount{0};

  /** Number of floor blocks (meta-blocks larger than maxItemsPerBlock). */
  int32_t floorBlockCount{0};

  /** Number of sub-blocks within floor blocks. */
  int32_t floorSubBlockCount{0};

  /** Number of "internal" blocks containing both terms and sub-blocks. */
  int32_t mixedBlockCount{0};

  /** Number of "leaf" blocks containing only terms. */
  int32_t termsOnlyBlockCount{0};

  /** Number of "internal" blocks containing only sub-blocks (no terms). */
  int32_t subBlocksOnlyBlockCount{0};

  /** Total number of blocks. */
  int32_t totalBlockCount{0};

  /**
   * Number of blocks at each prefix depth.
   * Grown dynamically as needed (Java uses ArrayUtil.grow).
   */
  std::vector<int32_t> blockCountByPrefixLen;

  /** Total number of bytes used to store term suffixes (after compression). */
  int64_t totalBlockSuffixBytes{0};

  /**
   * Number of times each compression method was used.
   * Index 0 = uncompressed, 1 = lowercase_ascii, 2 = LZ4.
   */
  int64_t compressionAlgorithms[3]{0, 0, 0};

  /** Total number of suffix bytes before compression. */
  int64_t totalUncompressedBlockSuffixBytes{0};

  /** Total number of bytes used to store term stats (not postings). */
  int64_t totalBlockStatsBytes{0};

  /**
   * Total bytes stored by the PostingsReaderBase plus other per-frame vInts.
   */
  int64_t totalBlockOtherBytes{0};

  // -------------------------------------------------------------------------
  // Diagnostics
  // -------------------------------------------------------------------------

  /** Return a multi-line human-readable summary (mirrors Java toString). */
  std::string toString() const;
};

}  // namespace lucene::codecs::blocktree
