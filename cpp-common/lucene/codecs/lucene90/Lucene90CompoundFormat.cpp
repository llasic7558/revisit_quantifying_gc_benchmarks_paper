#include "Lucene90CompoundFormat.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../IOException.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/ChecksumIndexInput.hpp"
#include "../../store/Directory.hpp"
#include "../../store/IndexInput.hpp"
#include "../../store/IndexOutput.hpp"
#include "../../store/IOContext.hpp"
#include "../CodecUtil.hpp"
#include "Lucene90CompoundReader.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// getCompoundReader
// ---------------------------------------------------------------------------

std::shared_ptr<lucene::store::Directory> Lucene90CompoundFormat::getCompoundReader(
    lucene::store::Directory& dir,
    const lucene::index::SegmentInfo& si,
    const lucene::store::IOContext& context) {
  return std::make_shared<Lucene90CompoundReader>(dir, si, context);
}

// ---------------------------------------------------------------------------
// write
// ---------------------------------------------------------------------------
// Ports Java Lucene90CompoundFormat.write.
//
// Implementation notes (C++ delta from Java):
//  - No PriorityQueue by size; we iterate si.files() in set order.  The
//    ordering is an optimisation only; correctness is unaffected.
//  - IndexOutput has no alignFilePointer; we pad manually to 8-byte alignment.
//  - No verifyAndCopyIndexHeader/checkFooter during copy; we copy raw bytes.
//    (Validation happens on open via Lucene90CompoundReader.)
//  - copyBytes is not available on DataOutput; we use a local buffer.

namespace {

// Align file pointer to the next multiple of `align` bytes by writing zeros.
// Returns the new position (after padding).
static int64_t alignTo(lucene::store::IndexOutput& out, int align) {
  int64_t pos = out.getFilePointer();
  int64_t rem = pos % align;
  if (rem != 0) {
    int64_t pad = align - rem;
    for (int64_t i = 0; i < pad; ++i) out.writeByte(0);
  }
  return out.getFilePointer();
}

// Copy `len` bytes from `src` (at current position) into `dst`.
static void copyBytes(lucene::store::DataInput& src,
                      lucene::store::DataOutput& dst,
                      int64_t len) {
  constexpr size_t BUF_SIZE = 8192;
  uint8_t buf[BUF_SIZE];
  int64_t remaining = len;
  while (remaining > 0) {
    size_t chunk = static_cast<size_t>(
        std::min(remaining, static_cast<int64_t>(BUF_SIZE)));
    src.readBytes(buf, chunk);
    dst.writeBytes(buf, chunk);
    remaining -= static_cast<int64_t>(chunk);
  }
}

}  // namespace

void Lucene90CompoundFormat::write(lucene::store::Directory& dir,
                                    lucene::index::SegmentInfo& si,
                                    const lucene::store::IOContext& context) {
  using lucene::index::IndexFileNames;

  const std::string dataFile =
      IndexFileNames::segmentFileName(si.getName(), "", DATA_EXTENSION);
  const std::string entriesFile =
      IndexFileNames::segmentFileName(si.getName(), "", ENTRIES_EXTENSION);

  auto data    = dir.createOutput(dataFile, context);
  auto entries = dir.createOutput(entriesFile, context);

  CodecUtil::writeIndexHeader(*data,    DATA_CODEC,  VERSION_CURRENT, si.getId().data(), "");
  CodecUtil::writeIndexHeader(*entries, ENTRY_CODEC, VERSION_CURRENT, si.getId().data(), "");

  const auto& files = si.files();
  entries->writeVInt(static_cast<int32_t>(files.size()));

  for (const std::string& file : files) {
    // Align to 8 bytes in .cfs.
    int64_t startOffset = alignTo(*data, 8);

    // Open source file, copy its raw bytes.
    auto src = dir.openInput(file, context);
    int64_t fileLen = src->length();
    copyBytes(*src, *data, fileLen);
    src->close();

    int64_t endOffset = data->getFilePointer();
    int64_t length    = endOffset - startOffset;

    // Write entry: stripped name, offset, length.
    entries->writeString(IndexFileNames::stripSegmentName(file));
    entries->writeLong(startOffset);
    entries->writeLong(length);
  }

  CodecUtil::writeFooter(*data);
  CodecUtil::writeFooter(*entries);

  data->close();
  entries->close();
}

}  // namespace lucene::codecs::lucene90
