#pragma once

#include <memory>
#include <string>

#include "../FieldInfosFormat.hpp"
#include "../../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0 (backward-codecs)
// org.apache.lucene.backward_codecs.lucene90.Lucene90FieldInfosFormat.
//
// Concrete FieldInfosFormat that reads/writes .fnm files using the
// "Lucene90FieldInfos" wire format (FORMAT_START = FORMAT_CURRENT = 0).
//
// Read side: fully implemented (Phase 2 Task 6).
// Write side: also ported to enable round-trip testing.
// TODO(Phase 4): write side audit against actual index files.

namespace lucene::store {
class Directory;
class IndexOutput;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs::lucene90 {

class Lucene90FieldInfosFormat : public lucene::codecs::FieldInfosFormat {
 public:
  // Wire-format constants.
  static constexpr const char* EXTENSION = "fnm";
  // Lucene90 codec name used in backward-compat segments.
  static constexpr const char* CODEC_NAME = "Lucene90FieldInfos";
  // Lucene94 codec name used in Lucene95Codec (current default).
  // Wire format adds vectorEncoding byte before vectorSimilarityFunction.
  static constexpr const char* CODEC_NAME_94 = "Lucene94FieldInfos";
  static constexpr int FORMAT_START = 0;
  static constexpr int FORMAT_CURRENT = FORMAT_START;

  // Field-flags bit masks (stored in the bits byte per field).
  static constexpr uint8_t STORE_TERMVECTOR  = 0x1;
  static constexpr uint8_t OMIT_NORMS        = 0x2;
  static constexpr uint8_t STORE_PAYLOADS    = 0x4;
  static constexpr uint8_t SOFT_DELETES_FIELD = 0x8;

  Lucene90FieldInfosFormat() = default;

  /**
   * Read the FieldInfos from {segmentName}.fnm (or with segmentSuffix) in the
   * given directory.  Validates the codec header (including segmentID) and the
   * footer CRC.
   */
  std::shared_ptr<lucene::index::FieldInfos> read(
      lucene::store::Directory& directory,
      const lucene::index::SegmentInfo& segmentInfo,
      const std::string& segmentSuffix,
      const lucene::store::IOContext& iocontext) override;

  /**
   * Write FieldInfos to {segmentName}.fnm in the given directory.
   * TODO(Phase 4): write side audit.
   */
  void write(lucene::store::Directory& directory,
             const lucene::index::SegmentInfo& segmentInfo,
             const std::string& segmentSuffix,
             const lucene::index::FieldInfos& infos,
             const lucene::store::IOContext& iocontext);
};

}  // namespace lucene::codecs::lucene90
