#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexWriter — Phase 7 slice.
//
// Implements addDocument + commit + close over DocumentsWriter (Phase 5) with:
//   - segments_N commit lifecycle via SegmentInfos::write + directory rename
//   - IndexFileDeleter checkpoint for refcount-based file tracking
//
// Phase 7 simplifications:
//   - Only OpenMode::CREATE supported.
//   - deleteDocuments / updateDocument(Term, Doc) throw (no deletes in Phase 7).
//   - forceMerge / maybeMerge are no-ops (NoMergePolicy).
//   - getReader() (NRT) throws.
//   - prepareCommit() is an alias for commit().

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace lucene::store {
class Directory;
}

namespace lucene::document {
class Document;
}

namespace lucene::index {
class DocumentsWriter;
class IndexFileDeleter;
class IndexWriterConfig;
class SegmentInfos;
}  // namespace lucene::index

namespace lucene::index {

class IndexWriter {
 public:
  /**
   * Open an IndexWriter on @p directory with @p config.
   * Phase 7: only OpenMode::CREATE is supported.
   */
  IndexWriter(std::shared_ptr<lucene::store::Directory> directory,
              std::shared_ptr<IndexWriterConfig> config);

  ~IndexWriter();

  // -------------------------------------------------------------------------
  // Document API
  // -------------------------------------------------------------------------

  /** Buffer a document. May trigger an auto-flush per FlushPolicy. */
  void addDocument(const lucene::document::Document& doc);

  /** Phase 7 stub — throws. */
  void deleteDocuments() {
    throw std::runtime_error("deleteDocuments: deletes not in Phase 7");
  }

  /** Phase 7 stub — throws. */
  void updateDocumentWithTerm() {
    throw std::runtime_error("updateDocument(Term,...): deletes not in Phase 7");
  }

  // -------------------------------------------------------------------------
  // Commit / close
  // -------------------------------------------------------------------------

  /**
   * Synchronous commit:
   *   1. flushAllThreads() on DocumentsWriter
   *   2. Write pending_segments_N via SegmentInfos::write(directory)
   *   3. Rename pending_segments_N -> segments_N
   *   4. IndexFileDeleter::checkpoint
   *
   * Returns the new generation.
   */
  int64_t commit();

  /** Alias for commit() in Phase 7. */
  int64_t prepareCommit() { return commit(); }

  /**
   * Close the writer. If commitOnClose is true and there are pending docs,
   * calls commit() first. Then closes deleter and marks writer closed.
   */
  void close();

  // -------------------------------------------------------------------------
  // Merge stubs (no-ops with NoMergePolicy)
  // -------------------------------------------------------------------------

  void forceMerge(int /*maxNumSegments*/) noexcept {}
  void forceMergeDeletes() noexcept {}
  void maybeMerge() noexcept {}

  // -------------------------------------------------------------------------
  // NRT stub
  // -------------------------------------------------------------------------

  /** getReader() is not supported in Phase 7. */
  void getReader() {
    throw std::runtime_error("getReader: NRT not in Phase 7");
  }

  // -------------------------------------------------------------------------
  // Accessors
  // -------------------------------------------------------------------------

  /** Total docs: buffered + committed. */
  int64_t maxDoc() const { return numDocsBuffered_ + numDocsCommitted_; }

  std::shared_ptr<SegmentInfos> getCurrentSegmentInfos() const { return segmentInfos_; }
  std::shared_ptr<lucene::store::Directory> getDirectory() const { return directory_; }
  bool isClosed() const { return closed_; }

 private:
  // Handle an auto-flushed FlushedSegment returned by DocumentsWriter::updateDocument.
  void applyAutoFlushedSegment(struct FlushedSegment&& fs);

  std::shared_ptr<lucene::store::Directory> directory_;
  std::shared_ptr<IndexWriterConfig> config_;
  std::shared_ptr<DocumentsWriter> docsWriter_;
  std::shared_ptr<SegmentInfos> segmentInfos_;
  std::shared_ptr<IndexFileDeleter> deleter_;

  int64_t numDocsBuffered_ = 0;
  int64_t numDocsCommitted_ = 0;
  bool closed_ = false;

  // The segments_N filename from the most recent successful commit.
  // Empty until the first commit.  Used to decRef the old segments_N file
  // when a new commit supersedes it.
  std::string lastCommittedSegmentsFile_;
};

}  // namespace lucene::index
