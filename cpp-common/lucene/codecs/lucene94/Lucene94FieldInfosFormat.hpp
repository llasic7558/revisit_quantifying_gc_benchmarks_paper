#pragma once

#include <memory>
#include <string>

#include "../FieldInfosFormat.hpp"
#include "../../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene94.Lucene94FieldInfosFormat.
//
// Concrete FieldInfosFormat that reads/writes .fnm files using the
// "Lucene94FieldInfos" wire format (FORMAT_START = FORMAT_CURRENT = 0).
//
// Wire format is identical to Lucene90 except:
//  - CODEC_NAME changes to "Lucene94FieldInfos"
//  - Per-field: vectorEncoding byte is always written (before
//    vectorSimilarityFunction), regardless of vectorDimension.
//
// Read side: fully implemented.
// Write side: ported to enable round-trip testing.

namespace lucene::store {
class Directory;
class IndexOutput;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs::lucene94 {

class Lucene94FieldInfosFormat : public lucene::codecs::FieldInfosFormat {
 public:
  // Wire-format constants.
  static constexpr const char* EXTENSION = "fnm";
  static constexpr const char* CODEC_NAME = "Lucene94FieldInfos";
  static constexpr int FORMAT_START = 0;
  static constexpr int FORMAT_CURRENT = FORMAT_START;

  // Field-flags bit masks (stored in the bits byte per field).
  static constexpr uint8_t STORE_TERMVECTOR  = 0x1;
  static constexpr uint8_t OMIT_NORMS        = 0x2;
  static constexpr uint8_t STORE_PAYLOADS    = 0x4;
  static constexpr uint8_t SOFT_DELETES_FIELD = 0x8;

  Lucene94FieldInfosFormat() = default;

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
   */
  void write(lucene::store::Directory& directory,
             const lucene::index::SegmentInfo& segmentInfo,
             const std::string& segmentSuffix,
             const lucene::index::FieldInfos& infos,
             const lucene::store::IOContext& iocontext);
};

}  // namespace lucene::codecs::lucene94
