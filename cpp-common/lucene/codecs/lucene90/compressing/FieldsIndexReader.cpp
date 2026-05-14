// C++ port of org.apache.lucene.codecs.lucene90.compressing.FieldsIndexReader
// (Lucene 9.7.0).
// Phase 2 Task 23.

#include "FieldsIndexReader.hpp"

#include <stdexcept>
#include <memory>
#include <utility>

#include "../../CodecUtil.hpp"
#include "../../../store/Directory.hpp"
#include "../../../store/IndexInput.hpp"
#include "../../../store/IOContext.hpp"
#include "../../../index/IndexFileNames.hpp"
#include "../../../util/packed/DirectMonotonicReader.hpp"

namespace lucene::codecs::lucene90::compressing {

// ---------------------------------------------------------------------------
// Impl — owns the IndexInput and DirectMonotonicReaders
// ---------------------------------------------------------------------------

struct FieldsIndexReader::Impl {
  std::shared_ptr<lucene::store::IndexInput> indexInput;

  // DirectMonotonicReaders — value-copied after construction
  lucene::util::packed::DirectMonotonicReader docs;
  lucene::util::packed::DirectMonotonicReader startPointers;

  Impl(lucene::util::packed::DirectMonotonicReader docs_in,
       lucene::util::packed::DirectMonotonicReader sp_in,
       std::shared_ptr<lucene::store::IndexInput> input)
      : indexInput(std::move(input)),
        docs(std::move(docs_in)),
        startPointers(std::move(sp_in)) {}
};

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

FieldsIndexReader::FieldsIndexReader(lucene::store::Directory& dir,
                                     const std::string& name,
                                     const std::string& suffix,
                                     const std::string& extension,
                                     const std::string& codecName,
                                     const uint8_t* id16,
                                     lucene::store::DataInput& metaIn) {
  // Read metadata fields from metaIn (same order as FieldsIndexWriter.finish())
  maxDoc_    = metaIn.readInt();
  blockShift_ = metaIn.readInt();
  numChunks_  = metaIn.readInt();
  docsStartPointer_ = metaIn.readLong();

  // Load meta for docs array
  auto docsMeta = lucene::util::packed::DirectMonotonicReader::loadMeta(
      metaIn, numChunks_, blockShift_);

  docsEndPointer_ = startPointersStartPointer_ = metaIn.readLong();

  // Load meta for startPointers array
  auto spMeta = lucene::util::packed::DirectMonotonicReader::loadMeta(
      metaIn, numChunks_, blockShift_);

  startPointersEndPointer_ = metaIn.readLong();
  maxPointer_ = metaIn.readLong();

  // Open the .fdx file
  const std::string fname =
      lucene::index::IndexFileNames::segmentFileName(name, suffix, extension);
  auto idxInput = dir.openInput(fname, lucene::store::IOContext{});

  // Validate header
  lucene::codecs::CodecUtil::checkIndexHeader(
      *idxInput,
      codecName + "Idx",
      VERSION_START,
      VERSION_CURRENT,
      id16,
      suffix);

  // Retrieve (but don't verify) footer checksum — validates structure
  lucene::codecs::CodecUtil::retrieveChecksum(*idxInput);

  // Build RandomAccessInput slices and create DirectMonotonicReaders
  auto docsSlice = idxInput->randomAccessSlice(
      docsStartPointer_, docsEndPointer_ - docsStartPointer_);
  auto spSlice = idxInput->randomAccessSlice(
      startPointersStartPointer_, startPointersEndPointer_ - startPointersStartPointer_);

  auto docsReader = lucene::util::packed::DirectMonotonicReader::getInstance(docsMeta, docsSlice);
  auto spReader   = lucene::util::packed::DirectMonotonicReader::getInstance(spMeta, spSlice);

  impl_ = std::make_unique<Impl>(
      std::move(docsReader),
      std::move(spReader),
      std::move(idxInput));
}

FieldsIndexReader::~FieldsIndexReader() = default;

// ---------------------------------------------------------------------------
// getStartPointer
// ---------------------------------------------------------------------------

int64_t FieldsIndexReader::getStartPointer(int docID) const {
  if (docID < 0 || docID >= maxDoc_) {
    throw std::out_of_range(
        std::string("docID=") + std::to_string(docID) +
        " out of range [0, " + std::to_string(maxDoc_) + ")");
  }
  // binarySearch for the block that contains docID
  // docs[i] = first docID of chunk i
  // We want the last block index b such that docs[b] <= docID.
  int64_t blockIndex = impl_->docs.binarySearch(0, numChunks_, docID);
  if (blockIndex < 0) {
    // Not exact match; insertion point = -blockIndex - 1
    // The block before that contains the docID
    blockIndex = -2 - blockIndex;  // = (-blockIndex - 1) - 1
  }
  return impl_->startPointers.get(blockIndex);
}

// ---------------------------------------------------------------------------
// checkIntegrity / close
// ---------------------------------------------------------------------------

void FieldsIndexReader::checkIntegrity() {
  lucene::codecs::CodecUtil::checksumEntireFile(*impl_->indexInput);
}

void FieldsIndexReader::close() {
  if (impl_ && impl_->indexInput) {
    impl_->indexInput->close();
  }
}

}  // namespace lucene::codecs::lucene90::compressing
