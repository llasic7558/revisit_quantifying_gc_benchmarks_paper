#pragma once

#include <memory>
#include <vector>

#include "ThreadState.hpp"

namespace lucene::index {

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.DocumentsWriterPerThreadPool.
// Controls DocumentsWriterPerThread instances during indexing.
//
// Phase 5 single-threaded simplification: just a single-ThreadState pool with no
// synchronization, priority queue, or lock management.
class DocumentsWriterPerThreadPool {
 public:
  DocumentsWriterPerThreadPool();
  ~DocumentsWriterPerThreadPool() = default;

  // Returns the single ThreadState (marked as in-use in multi-threaded version).
  // Phase 5 single-threaded: just returns the ThreadState.
  std::shared_ptr<ThreadState> getAndLock() { return threadState_; }

  // Release the ThreadState back to the pool (no-op in single-threaded version).
  void release(std::shared_ptr<ThreadState> /*state*/) {
    // Single-threaded: no locking required
  }

  // Returns all (one) ThreadStates in the pool.
  std::vector<std::shared_ptr<ThreadState>> allThreadStates() const {
    return {threadState_};
  }

  // Returns the count of ThreadStates (always 1 in Phase 5).
  size_t size() const { return 1; }

  // Returns whether this pool has been closed.
  bool isClosed() const { return closed_; }

  // Mark the pool as closed (no new ThreadStates can be obtained).
  void close() { closed_ = true; }

 private:
  std::shared_ptr<ThreadState> threadState_;
  bool closed_ = false;
};

}  // namespace lucene::index
