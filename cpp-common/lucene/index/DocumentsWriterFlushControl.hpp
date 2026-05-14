#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.DocumentsWriterFlushControl.
//
// Controls flushing of DocumentsWriterPerThread (DWPT) instances to disk.
// Tracks RAM and document count, and works with FlushPolicy to decide when
// to mark DWPTs as flush-pending.
//
// Phase 5 simplifications:
//   - Single-threaded: no ReentrantLock, no synchronized, no stall control.
//   - Just bookkeeping: RAM tracking + flush queue management.
//   - No multi-DWPT support (Phase 5 has one ThreadState, one DWPT).
//   - No delete queue tracking.

#include <cstdint>
#include <deque>
#include <memory>

namespace lucene::index {

// Forward declarations
class DocumentsWriterPerThread;
class DocumentsWriterPerThreadPool;
class FlushPolicy;
class ThreadState;
class LiveIndexWriterConfig;

class DocumentsWriterFlushControl {
 public:
  /**
   * Construct a DocumentsWriterFlushControl.
   *
   * @param config   IndexWriter configuration (provides maxBufferedDocs, RAMBufferSizeMB)
   * @param pool     The DWPT pool
   * @param flushPolicy  The policy that decides when to trigger flushes
   */
  DocumentsWriterFlushControl(std::shared_ptr<LiveIndexWriterConfig> config,
                              std::shared_ptr<DocumentsWriterPerThreadPool> pool,
                              std::shared_ptr<FlushPolicy> flushPolicy);

  ~DocumentsWriterFlushControl() = default;

  // =========================================================================
  // Document and RAM accounting
  // =========================================================================

  /**
   * Called after a document is added to a DWPT.
   * Updates RAM accounting and asks the FlushPolicy if a flush should be triggered.
   */
  void doAfterDocument(ThreadState& state);

  /**
   * Mark a ThreadState as flush-pending.
   * Its DWPT will be flushed by the next call to nextPendingFlush().
   */
  void setFlushPending(ThreadState& state);

  /**
   * Get the next pending DWPT to flush from the queue.
   * Returns nullptr if no DWPT is pending.
   */
  std::shared_ptr<DocumentsWriterPerThread> nextPendingFlush();

  /**
   * Mark all DWPTs as flush-pending (called during a full flush).
   */
  void markForFullFlush();

  // =========================================================================
  // Accounting queries
  // =========================================================================

  int64_t getActiveBytes() const { return activeBytes_; }

  int64_t getFlushBytes() const { return flushBytes_; }

  /**
   * Returns the maximum RAM buffer size in bytes.
   */
  int64_t maxRamBytes() const;

  /**
   * Returns true if any DWPT is waiting to be flushed.
   */
  bool anyFlushPending() const { return !flushQueue_.empty(); }

  // =========================================================================
  // Stall control (Phase 5: no-op)
  // =========================================================================

  /**
   * Phase 5 single-threaded: stall control is a no-op.
   */
  void waitIfStalled() { /* no-op */ }

 private:
  std::shared_ptr<LiveIndexWriterConfig> config_;
  std::shared_ptr<DocumentsWriterPerThreadPool> pool_;
  std::shared_ptr<FlushPolicy> flushPolicy_;

  // Queue of DWPTs waiting to be flushed.
  std::deque<std::shared_ptr<ThreadState>> flushQueue_;

  // RAM tracking:
  int64_t activeBytes_ = 0;   // Bytes in active (non-flushing) DWPTs
  int64_t flushBytes_ = 0;    // Bytes in DWPTs that are flush-pending
};

}  // namespace lucene::index
