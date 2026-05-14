#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.DocumentsWriterPerThread.
//
// Owns one IndexingChain (the segment's inversion pipeline) plus the per-DWPT
// SegmentInfo and FieldInfos.Builder.  flush() drives IndexingChain::flush()
// and returns a FlushedSegment describing the emitted files.
//
// Phase 5 simplifications:
//   - Single-threaded: no ReentrantLock, no AtomicLong, no synchronized.
//   - No deletes / DocumentsWriterDeleteQueue — stubbed out entirely.
//   - No soft-deletes, no liveDocs, no sortMap.
//   - bytesUsed_ is a rough estimate (numDocsInRAM * 1024).
//   - flush() returns FlushedSegment directly; no forwarding to DocumentsWriter
//     until Task 19.
//
// Phase 5 Task 17.

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

// FieldInfos must be fully included because we use FieldInfos::Builder (nested class).
#include "FieldInfos.hpp"

// Forward declarations
namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::document {
class Document;
}  // namespace lucene::document

namespace lucene::index {
class SegmentInfo;
class IndexingChain;
class LiveIndexWriterConfig;
}  // namespace lucene::index

namespace lucene::index {

// ---------------------------------------------------------------------------
// FlushedSegment — returned by DocumentsWriterPerThread::flush()
// ---------------------------------------------------------------------------

struct FlushedSegment {
  std::shared_ptr<SegmentInfo> segmentInfo;
  std::shared_ptr<FieldInfos> fieldInfos;
  std::vector<std::string> files;  // segment files emitted during this flush

  // Phase 5 omits: liveDocs, segmentCommitInfo (SegmentCommitInfo wiring),
  //   segmentUpdates, delCount, sortMap.
};

// ---------------------------------------------------------------------------
// DocumentsWriterPerThread
// ---------------------------------------------------------------------------

class DocumentsWriterPerThread {
 public:
  /**
   * Construct a DWPT for a fresh segment.
   *
   * @param indexCreatedVersionMajor  major version of the index (e.g. 9)
   * @param segmentName               name for the new segment (e.g. "_0")
   * @param directory                 directory to write segment files into
   * @param indexWriterConfig         analyzer, codec settings, etc.
   */
  DocumentsWriterPerThread(int32_t indexCreatedVersionMajor,
                           const std::string& segmentName,
                           std::shared_ptr<lucene::store::Directory> directory,
                           std::shared_ptr<LiveIndexWriterConfig> indexWriterConfig);

  ~DocumentsWriterPerThread();

  // -------------------------------------------------------------------------
  // Document ingestion
  // -------------------------------------------------------------------------

  /**
   * Process a single document — increment the doc counter and drive
   * IndexingChain::processDocument().
   */
  void updateDocument(const lucene::document::Document& doc);

  // -------------------------------------------------------------------------
  // Flush
  // -------------------------------------------------------------------------

  /**
   * Flush all buffered documents to disk via IndexingChain::flush().
   * Returns a FlushedSegment describing the emitted segment files.
   * The DWPT should not be reused after this call.
   */
  FlushedSegment flush();

  // -------------------------------------------------------------------------
  // Abort
  // -------------------------------------------------------------------------

  /**
   * Abort — discard all buffered state without writing.
   */
  void abort();

  // -------------------------------------------------------------------------
  // Accessors
  // -------------------------------------------------------------------------

  /** Number of documents buffered in this DWPT since construction (or last flush). */
  int32_t numDocsInRAM() const { return numDocsInRAM_; }

  /** Rough RAM bytes estimate (numDocsInRAM * 1024). */
  int64_t bytesUsed() const { return bytesUsed_; }

  /** True iff at least one document has been indexed. */
  bool isInitialized() const { return numDocsInRAM_ > 0; }

  /** True iff abort() was called. */
  bool isAborted() const { return aborted_; }

  /** Segment info for the current segment. */
  std::shared_ptr<SegmentInfo> getSegmentInfo() const { return segmentInfo_; }

 private:
  int32_t indexCreatedVersionMajor_;
  std::shared_ptr<SegmentInfo> segmentInfo_;
  std::shared_ptr<lucene::store::Directory> directory_;
  std::shared_ptr<LiveIndexWriterConfig> indexWriterConfig_;
  std::shared_ptr<FieldInfos::Builder> fieldInfosBuilder_;
  std::unique_ptr<IndexingChain> chain_;

  int32_t numDocsInRAM_ = 0;
  int64_t bytesUsed_    = 0;
  bool aborted_         = false;
};

}  // namespace lucene::index
