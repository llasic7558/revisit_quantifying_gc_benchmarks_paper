#pragma once

#include <memory>

namespace lucene::analysis {
class Analyzer;
}

namespace lucene::index {

// Forward declarations
class DocumentsWriterFlushControl;  // Task 18
class LiveIndexWriterConfig;
class ThreadState;

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FlushPolicy.
// Abstract base class that controls when segments are flushed from RAM to disk.
//
// The policy is consulted on each document add/update/delete to decide if a
// flush should be triggered based on RAM usage or document count.
class FlushPolicy {
 public:
  virtual ~FlushPolicy() = default;

  // Called when a document is inserted or updated.
  // The policy should check RAM usage and document count, and if thresholds are
  // exceeded, mark the given state as flush-pending via control.setFlushPending().
  virtual void onInsert(DocumentsWriterFlushControl& control,
                        ThreadState& state) = 0;

  // Initialize the policy with the index writer configuration.
  // Called once when the IndexWriter is created.
  virtual void init(std::shared_ptr<LiveIndexWriterConfig> config);

 protected:
  std::shared_ptr<LiveIndexWriterConfig> indexWriterConfig_;
};

}  // namespace lucene::index
