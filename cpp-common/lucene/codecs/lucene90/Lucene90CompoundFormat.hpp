#pragma once

// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene90.Lucene90CompoundFormat
// Phase 2 Task 7.

#include <memory>
#include <string>

#include "../CompoundFormat.hpp"

namespace lucene::codecs::lucene90 {

/**
 * Lucene 9.0 compound file format.
 *
 * Bundles multiple per-segment files into:
 *   _<seg>.cfs — concatenated data
 *   _<seg>.cfe — entries map (filename → {offset, length})
 */
class Lucene90CompoundFormat : public lucene::codecs::CompoundFormat {
 public:
  static constexpr const char* DATA_EXTENSION    = "cfs";
  static constexpr const char* ENTRIES_EXTENSION = "cfe";
  static constexpr const char* DATA_CODEC        = "Lucene90CompoundData";
  static constexpr const char* ENTRY_CODEC       = "Lucene90CompoundEntries";
  static constexpr int VERSION_START   = 0;
  static constexpr int VERSION_CURRENT = VERSION_START;

  Lucene90CompoundFormat() = default;

  /**
   * Returns a read-only Directory view of the compound segment.
   */
  std::shared_ptr<lucene::store::Directory> getCompoundReader(
      lucene::store::Directory& dir,
      const lucene::index::SegmentInfo& si,
      const lucene::store::IOContext& context) override;

  /**
   * Writes the compound files (.cfs + .cfe) for the given segment.
   *
   * The segment's files() set must already be populated.
   * Each file is copied verbatim (header, body, footer) into the .cfs stream,
   * aligned to 8-byte boundaries.  The .cfe stream records each entry's
   * stripped name, start offset, and length.
   *
   * Note: alignFilePointer is not available on the abstract IndexOutput; we
   * pad manually to Long.BYTES (8-byte) alignment.
   */
  void write(lucene::store::Directory& dir,
             lucene::index::SegmentInfo& si,
             const lucene::store::IOContext& context);
};

}  // namespace lucene::codecs::lucene90
