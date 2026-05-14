#include "Lucene90SegmentInfoFormat.hpp"

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <algorithm>
#include <exception>
#include <memory>
#include <utility>

#include "../../CorruptIndexException.hpp"
#include "../../IOException.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/ChecksumIndexInput.hpp"
#include "../../store/DataInput.hpp"
#include "../../store/DataOutput.hpp"
#include "../../store/Directory.hpp"
#include "../../store/IOContext.hpp"
#include "../../store/IndexOutput.hpp"
#include "../CodecUtil.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// read
// ---------------------------------------------------------------------------

std::shared_ptr<lucene::index::SegmentInfo> Lucene90SegmentInfoFormat::read(
    std::shared_ptr<lucene::store::Directory> directory,
    const std::string& segmentName,
    const std::vector<uint8_t>& segmentID,
    const lucene::store::IOContext& context) {
  using lucene::index::SegmentInfo;

  // segmentID must be exactly 16 bytes (CodecUtil::ID_LENGTH).
  if (static_cast<int>(segmentID.size()) != CodecUtil::ID_LENGTH) {
    throw lucene::IllegalArgumentException(
        "segmentID must be " + std::to_string(CodecUtil::ID_LENGTH) +
        " bytes, got " + std::to_string(segmentID.size()));
  }

  const std::string fileName =
      lucene::index::IndexFileNames::segmentFileName(segmentName, "", SI_EXTENSION);

  auto input = directory->openChecksumInput(fileName, context);

  std::exception_ptr priorE = nullptr;
  std::shared_ptr<SegmentInfo> si;

  try {
    // Validate codec header (also checks segmentID and empty suffix).
    CodecUtil::checkIndexHeader(*input, NAME, VERSION_START, VERSION_CURRENT,
                                segmentID.data(), "");

    // --- version (major, minor, bugfix as big-endian ints) ---
    int32_t vMajor  = input->readInt();
    int32_t vMinor  = input->readInt();
    int32_t vBugfix = input->readInt();
    SegmentInfo::Version version{vMajor, vMinor, vBugfix};

    // --- minVersion (hasMinVersion byte + optional 3 ints) ---
    std::optional<SegmentInfo::Version> minVersion;
    uint8_t hasMinVersion = input->readByte();
    if (hasMinVersion == 0) {
      minVersion = std::nullopt;
    } else if (hasMinVersion == 1) {
      int32_t mvMajor  = input->readInt();
      int32_t mvMinor  = input->readInt();
      int32_t mvBugfix = input->readInt();
      minVersion = SegmentInfo::Version{mvMajor, mvMinor, mvBugfix};
    } else {
      throw lucene::CorruptIndexException(
          "Illegal boolean value " + std::to_string(hasMinVersion) +
          " in " + fileName);
    }

    // --- docCount (signed big-endian int) ---
    int32_t docCount = input->readInt();
    if (docCount < 0) {
      throw lucene::CorruptIndexException(
          "invalid docCount: " + std::to_string(docCount) + " in " + fileName);
    }

    // --- isCompoundFile (byte SI_NO=0 / SI_YES=1) ---
    uint8_t cfByte = input->readByte();
    bool isCompoundFile = (cfByte == SI_YES);

    // --- diagnostics map ---
    auto diagnostics = input->readMapOfStrings();

    // --- files set ---
    auto files = input->readSetOfStrings();

    // --- attributes map ---
    auto attributes = input->readMapOfStrings();

    // --- indexSort (VInt numSortFields; DaCapo always 0) ---
    int32_t numSortFields = input->readVInt();
    if (numSortFields > 0) {
      throw lucene::UnsupportedOperationException(
          "indexSort is not supported in this C++ port (numSortFields=" +
          std::to_string(numSortFields) + ")");
    } else if (numSortFields < 0) {
      throw lucene::CorruptIndexException(
          "invalid index sort field count: " + std::to_string(numSortFields) +
          " in " + fileName);
    }
    // numSortFields == 0 => indexSort = null (not set)

    // Convert segmentID vector to array<uint8_t,16>.
    std::array<uint8_t, 16> idArr{};
    std::copy(segmentID.begin(), segmentID.end(), idArr.begin());

    // Construct SegmentInfo — codec is nullptr; caller sets it via setCodec().
    si = std::make_shared<SegmentInfo>(
        directory,
        version,
        minVersion,
        segmentName,
        docCount,
        isCompoundFile,
        /*codec=*/nullptr,
        std::move(diagnostics),
        idArr,
        std::move(attributes));

    si->setFiles(files);
  } catch (...) {
    priorE = std::current_exception();
  }

  // Always validate footer (rethrows priorE if set, then checks CRC).
  CodecUtil::checkFooter(*input, priorE);

  return si;
}

// ---------------------------------------------------------------------------
// write
// ---------------------------------------------------------------------------
// TODO(Phase 4): write side audit against actual DaCapo index files.

void Lucene90SegmentInfoFormat::write(std::shared_ptr<lucene::store::Directory> directory,
                                       lucene::index::SegmentInfo& si,
                                       const lucene::store::IOContext& context) {
  using lucene::index::IndexFileNames;
  using lucene::index::SegmentInfo;

  const std::string fileName =
      IndexFileNames::segmentFileName(si.getName(), "", SI_EXTENSION);

  auto output = directory->createOutput(fileName, context);

  // Add the file to the segment's file set before writing, matching Java.
  si.addFile(fileName);

  CodecUtil::writeIndexHeader(*output, NAME, VERSION_CURRENT,
                               si.getId().data(), "");

  // version
  const auto& ver = si.getVersion();
  output->writeInt(ver.major);
  output->writeInt(ver.minor);
  output->writeInt(ver.bugfix);

  // minVersion
  const auto& minVer = si.getMinVersion();
  if (!minVer.has_value()) {
    output->writeByte(static_cast<uint8_t>(0));
  } else {
    output->writeByte(static_cast<uint8_t>(1));
    output->writeInt(minVer->major);
    output->writeInt(minVer->minor);
    output->writeInt(minVer->bugfix);
  }

  // docCount
  output->writeInt(static_cast<int32_t>(si.maxDoc()));

  // isCompoundFile
  output->writeByte(si.getUseCompoundFile() ? SI_YES : SI_NO);

  // diagnostics
  output->writeMapOfStrings(si.getDiagnostics());

  // files
  output->writeSetOfStrings(si.files());

  // attributes
  output->writeMapOfStrings(si.getAttributes());

  // indexSort: always 0 (not supported in this port)
  output->writeVInt(0);

  CodecUtil::writeFooter(*output);
  output->close();
}

}  // namespace lucene::codecs::lucene90
