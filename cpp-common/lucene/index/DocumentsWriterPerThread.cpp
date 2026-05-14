// DocumentsWriterPerThread.cpp
//
// Phase 5 Task 17 — see header for full documentation.

#include "DocumentsWriterPerThread.hpp"

#include <set>
#include <stdexcept>
#include <vector>
#include <memory>
#include <utility>

#include "../codecs/SegmentWriteState.hpp"
#include "../codecs/lucene90/Lucene90SegmentInfoFormat.hpp"
#include "../codecs/lucene95/Lucene95Codec.hpp"
#include "../store/FlushInfo.hpp"
#include "../store/IOContext.hpp"
#include "FieldInfos.hpp"
// Include these before IndexingChain.hpp so that PerField's inline constructor/
// destructor (which holds unique_ptr<FieldInvertState> + unique_ptr<NormValuesWriter>)
// can see the complete types when the destructor is instantiated.
#include "FieldInvertState.hpp"
#include "NormValuesWriter.hpp"
#include "IndexingChain.hpp"
#include "LiveIndexWriterConfig.hpp"
#include "SegmentInfo.hpp"

namespace lucene::index {

// =============================================================================
// Constructor
// =============================================================================

DocumentsWriterPerThread::DocumentsWriterPerThread(
    int32_t indexCreatedVersionMajor,
    const std::string& segmentName,
    std::shared_ptr<lucene::store::Directory> directory,
    std::shared_ptr<LiveIndexWriterConfig> indexWriterConfig)
    : indexCreatedVersionMajor_(indexCreatedVersionMajor),
      directory_(std::move(directory)),
      indexWriterConfig_(std::move(indexWriterConfig)) {

  // Build FieldInfos::Builder — collects per-segment field metadata.
  fieldInfosBuilder_ = std::make_shared<FieldInfos::Builder>();

  // Build SegmentInfo skeleton.
  // maxDoc is set to -1 now; will be updated to numDocsInRAM_ in flush().
  SegmentInfo::Version ver{9, 7, 0};

  // Generate a simple deterministic ID from the segment name.
  std::array<uint8_t, 16> segId{};
  for (size_t i = 0; i < segmentName.size() && i < 16; ++i) {
    segId[i] = static_cast<uint8_t>(segmentName[i]);
  }

  // Codec must be non-null and reachable by Java SPI, otherwise readers
  // (incl. Java's StandardDirectoryReader) reject segments_N with
  // "An SPI class of type org.apache.lucene.codecs.Codec with name '' does not exist".
  // The cpp port hardcodes Lucene90 formats throughout the writer, which matches
  // what Lucene95Codec wraps — so report ourselves as "Lucene95".
  segmentInfo_ = std::make_shared<SegmentInfo>(
      directory_,
      ver,
      ver,
      segmentName,
      /*maxDoc=*/-1,
      /*isCompoundFile=*/false,
      /*codec=*/std::make_shared<lucene::codecs::lucene95::Lucene95Codec>(),
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});

  // Initialise the file set so codec writers can call si->addFile() during flush.
  segmentInfo_->setFiles(std::set<std::string>{});

  // Attributes the Lucene 9.7 reader probes during open. Java's
  // Lucene90StoredFieldsFormat.fieldsWriter() sets these as a side effect;
  // we do it eagerly here because the cpp StoredFieldsConsumer takes a
  // const SegmentInfo&. Without these, Java readers fail with
  // "missing value for Lucene90StoredFieldsFormat.mode".
  segmentInfo_->putAttribute("Lucene90StoredFieldsFormat.mode", "BEST_SPEED");

  // Build IndexingChain — the per-DWPT inversion + storage pipeline.
  chain_ = std::make_unique<IndexingChain>(
      indexCreatedVersionMajor_,
      segmentInfo_,
      directory_,
      fieldInfosBuilder_,
      indexWriterConfig_);
}

// =============================================================================
// Destructor
// =============================================================================

DocumentsWriterPerThread::~DocumentsWriterPerThread() = default;

// =============================================================================
// updateDocument
// =============================================================================

void DocumentsWriterPerThread::updateDocument(
    const lucene::document::Document& doc) {
  if (aborted_) {
    throw std::logic_error(
        "DocumentsWriterPerThread::updateDocument called after abort()");
  }

  // Assign the next document ID (0-based) and index it.
  const int32_t docID = numDocsInRAM_++;
  chain_->processDocument(docID, doc);

  // Rough RAM estimate: 1 KB per document.
  bytesUsed_ = static_cast<int64_t>(numDocsInRAM_) * 1024;
}

// =============================================================================
// flush
// =============================================================================

FlushedSegment DocumentsWriterPerThread::flush() {
  if (aborted_) {
    throw std::logic_error(
        "DocumentsWriterPerThread::flush() called after abort()");
  }
  if (numDocsInRAM_ == 0) {
    throw std::logic_error(
        "DocumentsWriterPerThread::flush() called with no buffered documents");
  }

  // 1. Stamp the final document count into SegmentInfo.
  segmentInfo_->setMaxDoc(numDocsInRAM_);

  // 2. Snapshot the FieldInfos at flush time.
  //    IndexingChain::flush() calls fieldInfosBuilder_->finish() internally and
  //    writes the .fnm file; we call finish() again here to get our own copy.
  //    finish() is idempotent (creates a new snapshot each call).
  auto finalFieldInfos =
      std::make_shared<FieldInfos>(fieldInfosBuilder_->finish());

  // 3. Build SegmentWriteState with a proper FLUSH IOContext.
  auto flushInfo = std::make_shared<lucene::store::FlushInfo>(
      numDocsInRAM_, bytesUsed_);
  lucene::codecs::SegmentWriteState flushState(
      directory_,
      segmentInfo_,
      finalFieldInfos,
      lucene::store::IOContext(flushInfo));

  // 4. Drive the indexing chain (stored fields, norms, postings, field infos).
  chain_->flush(flushState);

  // 5. Write _N.si (Lucene90SegmentInfoFormat).
  //    Must be written AFTER all component files so segmentInfo_->files() is complete.
  {
    lucene::codecs::lucene90::Lucene90SegmentInfoFormat siFmt;
    lucene::store::IOContext ctx = lucene::store::IOContext::DEFAULT_CTX();
    siFmt.write(directory_, *segmentInfo_, ctx);
  }

  // 6. Collect emitted files from SegmentInfo (codec writers call si->addFile()
  //    as they create each file).
  const std::set<std::string>& fileSet = segmentInfo_->files();
  std::vector<std::string> fileVec(fileSet.begin(), fileSet.end());

  // 6. Construct and return the FlushedSegment descriptor.
  FlushedSegment fs;
  fs.segmentInfo = segmentInfo_;
  fs.fieldInfos  = finalFieldInfos;
  fs.files       = std::move(fileVec);
  return fs;
}

// =============================================================================
// abort
// =============================================================================

void DocumentsWriterPerThread::abort() {
  aborted_ = true;
  chain_->abort();
}

}  // namespace lucene::index
