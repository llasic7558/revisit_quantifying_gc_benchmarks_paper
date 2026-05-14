#pragma once

#include <memory>

namespace lucene::index {

// Forward declaration — full definition in Task 17
class DocumentsWriterPerThread;

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.ThreadState.
// Holds one DocumentsWriterPerThread (DWPT) for a single thread.
//
// Phase 5 single-threaded simplification: just a holder with no synchronization.
class ThreadState {
 public:
  // One DWPT per ThreadState (may be null between checkin/checkout).
  std::shared_ptr<DocumentsWriterPerThread> dwpt;

  // Tracks if a flush has been scheduled for this thread.
  bool flushPending = false;

  ThreadState() = default;
  ~ThreadState() = default;

  // Clear the DWPT reference (typically after checkout for flushing).
  void reset() { dwpt = nullptr; }

  // Returns true if this ThreadState has an initialized DWPT.
  bool isInitialized() const { return dwpt != nullptr; }
};

}  // namespace lucene::index
