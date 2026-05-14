#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.DocumentsWriter.
//
// Top-level entry point for document indexing. Accepts documents, routes them
// to DocumentsWriterPerThread instances, and manages flushing via
// DocumentsWriterFlushControl.
//
// Phase 5 simplifications:
//   - Single-threaded: only one ThreadState, one active DWPT at a time.
//   - No deletes / DocumentsWriterDeleteQueue.
//   - No multi-threaded coordination.
//   - Synchronous flushing: flushes happen directly in addDocument if policy fires.

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::document {
class Document;
}  // namespace lucene::document

namespace lucene::index {

// Forward declarations
class DocumentsWriterPerThread;
class DocumentsWriterFlushControl;
class DocumentsWriterPerThreadPool;
class FlushPolicy;
class LiveIndexWriterConfig;
class ThreadState;

struct FlushedSegment;

class DocumentsWriter {
 public:
  /**
   * Construct a DocumentsWriter.
   *
   * @param indexCreatedVersionMajor  major version of the index
   * @param directory                 directory to write segment files into
   * @param config                    IndexWriter configuration
   */
  DocumentsWriter(int32_t indexCreatedVersionMajor,
                  std::shared_ptr<lucene::store::Directory> directory,
                  std::shared_ptr<LiveIndexWriterConfig> config);

  ~DocumentsWriter() = default;

  // =========================================================================
  // Document addition
  // =========================================================================

  /**
   * Add a single document to the index.
   * May trigger a synchronous flush if the FlushPolicy fires.
   * Returns a FlushedSegment if a flush occurred, or std::nullopt otherwise.
   */
  std::optional<FlushedSegment> updateDocument(
      const lucene::document::Document& doc);

  // =========================================================================
  // Flushing
  // =========================================================================

  /**
   * Flush all buffered documents to disk.
   * Returns a vector of FlushedSegments.
   */
  std::vector<FlushedSegment> flushAllThreads();

  // =========================================================================
  // Segment tracking
  // =========================================================================

  size_t numSegmentsCreated() const { return numSegmentsCreated_; }

 private:
  // Ensure the current ThreadState's DWPT is initialized.
  // If null, create a fresh DWPT with a new segment name.
  void ensureDWPT(ThreadState& state);

  // Drain the flush control's queue and flush each pending DWPT.
  std::vector<FlushedSegment> drainPending();

  int32_t indexCreatedVersionMajor_;
  std::shared_ptr<lucene::store::Directory> directory_;
  std::shared_ptr<LiveIndexWriterConfig> config_;
  std::shared_ptr<DocumentsWriterPerThreadPool> pool_;
  std::shared_ptr<FlushPolicy> flushPolicy_;
  std::shared_ptr<DocumentsWriterFlushControl> flushControl_;

  int32_t segmentCounter_ = 0;
  size_t numSegmentsCreated_ = 0;
};

}  // namespace lucene::index
