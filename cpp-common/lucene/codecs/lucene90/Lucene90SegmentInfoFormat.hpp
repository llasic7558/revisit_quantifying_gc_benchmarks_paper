#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "../SegmentInfoFormat.hpp"
#include "../../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene90.Lucene90SegmentInfoFormat.
//
// Concrete SegmentInfoFormat that reads/writes .si files using the
// "Lucene90SegmentInfo" wire format (VERSION_START = VERSION_CURRENT = 0).
//
// Read side: fully implemented (Phase 2 Task 5).
// Write side: also ported to enable round-trip testing.
// TODO(Phase 4): write side audit against actual index files.

namespace lucene::store {
class Directory;
class IndexOutput;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
}  // namespace lucene::index

namespace lucene::codecs::lucene90 {

class Lucene90SegmentInfoFormat : public lucene::codecs::SegmentInfoFormat {
 public:
  static constexpr const char* NAME = "Lucene90SegmentInfo";
  static constexpr int VERSION_START = 0;
  static constexpr int VERSION_CURRENT = VERSION_START;
  static constexpr const char* SI_EXTENSION = "si";

  // Byte values written for isCompoundFile.
  static constexpr uint8_t SI_NO  = 0x00;
  static constexpr uint8_t SI_YES = 0x01;

  Lucene90SegmentInfoFormat() = default;

  /**
   * Read a SegmentInfo from {segmentName}.si in the given directory.
   * The returned SegmentInfo has codec == nullptr; the caller (SegmentInfos)
   * is responsible for calling si->setCodec(codec) after construction.
   */
  std::shared_ptr<lucene::index::SegmentInfo> read(
      std::shared_ptr<lucene::store::Directory> directory,
      const std::string& segmentName,
      const std::vector<uint8_t>& segmentID,
      const lucene::store::IOContext& context) override;

  /**
   * Write a SegmentInfo to {si.getName()}.si in the given directory.
   * TODO(Phase 4): write side audit.
   */
  void write(std::shared_ptr<lucene::store::Directory> directory,
             lucene::index::SegmentInfo& si,
             const lucene::store::IOContext& context);
};

}  // namespace lucene::codecs::lucene90
