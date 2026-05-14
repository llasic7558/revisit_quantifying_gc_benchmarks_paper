// Phase 7 Task 5 — IndexWriter implementation.
//
// Wraps DocumentsWriter (Phase 5) with:
//   - SegmentInfos-based segments_N commit lifecycle
//   - IndexFileDeleter refcount checkpoint
//
// Phase 7 simplifications documented in IndexWriter.hpp.

#include "IndexWriter.hpp"

#include <array>
#include <stdexcept>
#include <string>
#include <memory>
#include <utility>

#include "DocumentsWriter.hpp"
#include "DocumentsWriterPerThread.hpp"  // FlushedSegment
#include "IndexFileDeleter.hpp"
#include "IndexFileNames.hpp"
#include "IndexWriterConfig.hpp"
#include "SegmentCommitInfo.hpp"
#include "SegmentInfo.hpp"
#include "SegmentInfos.hpp"
#include "../document/Document.hpp"
#include "../store/Directory.hpp"

namespace lucene::index {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

IndexWriter::IndexWriter(std::shared_ptr<lucene::store::Directory> directory,
                         std::shared_ptr<IndexWriterConfig> config)
    : directory_(std::move(directory)), config_(std::move(config)) {
  if (!directory_) throw std::invalid_argument("IndexWriter: directory must not be null");
  if (!config_)    throw std::invalid_argument("IndexWriter: config must not be null");

  // Phase 7: only CREATE is supported.
  if (config_->getOpenMode() != OpenMode::CREATE) {
    throw std::runtime_error(
        "IndexWriter: only OpenMode::CREATE is supported in Phase 7");
  }

  // Build a LiveIndexWriterConfig view for DocumentsWriter.
  // IndexWriterConfig IS-A LiveIndexWriterConfig (by inheritance), so cast is safe.
  auto liveCfg = std::static_pointer_cast<LiveIndexWriterConfig>(config_);

  // Phase 5 DocumentsWriter.
  docsWriter_ = std::make_shared<DocumentsWriter>(
      /*indexCreatedVersionMajor=*/9, directory_, liveCfg);

  // Fresh SegmentInfos — no segments yet.
  segmentInfos_ = std::make_shared<SegmentInfos>(/*indexCreatedVersionMajor=*/9);
  segmentInfos_->luceneVersion = "9.7.0";
  segmentInfos_->minSegmentLuceneVersion = "9.7.0";
  segmentInfos_->version = 0;
  segmentInfos_->counter = 0;
  // Leave segmentInfos_->id all-zero (will be written as-is).

  // IndexFileDeleter: pass nullptr for the initial commit — no files on disk yet
  // (OpenMode::CREATE, fresh directory).  checkpoint() on first commit will incRef
  // the segment files and set currentSegments_.
  deleter_ = std::make_shared<IndexFileDeleter>(directory_, nullptr);
}

// ---------------------------------------------------------------------------
// Destructor
// ---------------------------------------------------------------------------

IndexWriter::~IndexWriter() {
  if (!closed_) {
    try { close(); } catch (...) {}
  }
}

// ---------------------------------------------------------------------------
// addDocument
// ---------------------------------------------------------------------------

void IndexWriter::addDocument(const lucene::document::Document& doc) {
  if (closed_) throw std::runtime_error("IndexWriter is closed");

  auto flushed = docsWriter_->updateDocument(doc);
  ++numDocsBuffered_;

  if (flushed.has_value()) {
    // FlushPolicy fired an auto-flush. Register the new segment immediately.
    applyAutoFlushedSegment(std::move(flushed.value()));
  }
}

// ---------------------------------------------------------------------------
// applyAutoFlushedSegment — helper for auto-flush during addDocument
// ---------------------------------------------------------------------------

void IndexWriter::applyAutoFlushedSegment(FlushedSegment&& fs) {
  auto& si = fs.segmentInfo;

  // Build a deterministic per-SCI id from segment id.
  std::array<uint8_t, 16> sciId{};
  const auto& segId = si->getId();
  for (size_t k = 0; k < 16; ++k) {
    sciId[k] = static_cast<uint8_t>(segId[k] ^ 0xAB);
  }

  auto sci = std::make_shared<SegmentCommitInfo>(
      si,
      /*delCount=*/0,
      /*softDelCount=*/0,
      /*delGen=*/-1,
      /*fieldInfosGen=*/-1,
      /*dvGen=*/-1,
      sciId);

  segmentInfos_->add(sci);
  // incRef ALL emitted files so checkpoint's cleanup doesn't delete them.
  // (SegmentInfo::files() only tracks _N.si; the rest live in FlushedSegment::files.)
  deleter_->incRef(fs.files);

  int32_t flushedDocs = si->maxDoc();
  numDocsCommitted_ += flushedDocs;
  // The docs that were buffered for this DWPT are now committed.
  // numDocsBuffered_ was already incremented by addDocument, so subtract.
  if (numDocsBuffered_ >= flushedDocs) {
    numDocsBuffered_ -= flushedDocs;
  } else {
    numDocsBuffered_ = 0;
  }
}

// ---------------------------------------------------------------------------
// commit
// ---------------------------------------------------------------------------

int64_t IndexWriter::commit() {
  if (closed_) throw std::runtime_error("IndexWriter is closed");

  // 1. Flush all buffered docs.
  auto flushedSegments = docsWriter_->flushAllThreads();
  for (auto& fs : flushedSegments) {
    auto& si = fs.segmentInfo;

    std::array<uint8_t, 16> sciId{};
    const auto& segId = si->getId();
    for (size_t k = 0; k < 16; ++k) {
      sciId[k] = static_cast<uint8_t>(segId[k] ^ 0xAB);
    }

    auto sci = std::make_shared<SegmentCommitInfo>(
        si,
        /*delCount=*/0,
        /*softDelCount=*/0,
        /*delGen=*/-1,
        /*fieldInfosGen=*/-1,
        /*dvGen=*/-1,
        sciId);

    segmentInfos_->add(sci);
    // Explicitly track all files emitted by this flush so the deleter does not
    // delete them during checkpoint's "unreferenced codec file" cleanup pass.
    // Note: SegmentInfo::files() only contains _N.si (registered by
    // Lucene90SegmentInfoFormat::write), NOT the other codec files (_N.fnm,
    // _N.fdt, etc.).  Those files are in FlushedSegment::files, so we incRef
    // them here explicitly.
    deleter_->incRef(fs.files);
    numDocsCommitted_ += si->maxDoc();
  }
  numDocsBuffered_ = 0;

  // 2. Bump version counter (mirrors Java IndexWriter.commitInternal).
  segmentInfos_->version += 1;

  // 3. Write pending_segments_N.
  //    SegmentInfos::write(directory) auto-increments generation_ and writes
  //    the file as "pending_segments_<gen>".  After it returns we rename.
  segmentInfos_->write(directory_);

  int64_t gen = segmentInfos_->getGeneration();

  // Build expected names using IndexFileNames helpers.
  std::string pendingName =
      IndexFileNames::fileNameFromGeneration(IndexFileNames::PENDING_SEGMENTS, "", gen);
  std::string finalName =
      IndexFileNames::fileNameFromGeneration(IndexFileNames::SEGMENTS, "", gen);

  // 4. Atomic rename: pending_segments_N -> segments_N.
  directory_->rename(pendingName, finalName);

  // 5a. decRef the previous segments_N file so the deleter can delete it.
  if (!lastCommittedSegmentsFile_.empty()) {
    deleter_->decRef(std::vector<std::string>{lastCommittedSegmentsFile_});
  }

  // 5b. incRef the new segments_N file so the deleter tracks it as live.
  deleter_->incRef(std::vector<std::string>{finalName});
  lastCommittedSegmentsFile_ = finalName;

  // 6. incRef ALL segment data files currently in the directory that were
  //    produced by this commit.  We cannot rely on SegmentInfo::files() because
  //    the codec writers in Phase 5 do not call si->addFile() for every file
  //    they emit (only Lucene90SegmentInfoFormat does).  Instead we scan the
  //    directory for files that start with "_" (segment data) and have not been
  //    incRef'd yet.  This is safe for Phase 7 (single-writer, CREATE mode).
  {
    std::vector<std::string> allFiles = directory_->listAll();
    std::vector<std::string> segDataFiles;
    segDataFiles.reserve(allFiles.size());
    for (const auto& f : allFiles) {
      if (!f.empty() && f[0] == '_') {
        segDataFiles.push_back(f);
      }
    }
    deleter_->incRef(segDataFiles);
  }

  // 7. Checkpoint: update the deleter's notion of current segments.
  //    Because we have already incRef'd every codec file above, the cleanup
  //    scan inside checkpoint() will find all files referenced and skip them.
  deleter_->checkpoint(segmentInfos_);

  return gen;
}

// ---------------------------------------------------------------------------
// close
// ---------------------------------------------------------------------------

void IndexWriter::close() {
  if (closed_) return;

  // If commitOnClose is set and there are pending docs or un-committed segments,
  // perform a final commit.
  bool hasPending = (numDocsBuffered_ > 0) || !segmentInfos_->segments.empty();
  if (config_->getCommitOnClose() && hasPending) {
    try {
      commit();
    } catch (...) {
      // Best-effort: still close the deleter below.
    }
  }

  // Note: we intentionally do NOT call deleter_->close() here.
  // IndexFileDeleter::close() decrefs currentSegments, which would delete all
  // committed segment files from disk — but we want those to persist after
  // the writer closes. The deleter is only used for cleanup of old commits
  // during the writer's lifetime, not for teardown.
  closed_ = true;
}

}  // namespace lucene::index
