#pragma once

#include "FlushPolicy.hpp"

namespace lucene::index {

// Forward declaration
class DocumentsWriterFlushControl;
class ThreadState;

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FlushByRamOrCountsPolicy.
// Default FlushPolicy implementation that flushes based on RAM usage or document count.
//
// Triggers a flush when:
//   1. bufferedDocs >= maxBufferedDocs (if maxBufferedDocs is set)
//   2. RAM usage >= RAMBufferSizeMB (if RAMBufferSizeMB is set)
class FlushByRamOrCountsPolicy : public FlushPolicy {
 public:
  ~FlushByRamOrCountsPolicy() override = default;

  // Called when a document is inserted or updated.
  // Checks if either maxBufferedDocs or RAMBufferSizeMB thresholds are exceeded.
  //
  // Phase 5 Tasks 15-16: body is stubbed with a comment indicating Task 18 will
  // wire it up once DocumentsWriterFlushControl methods are available.
  void onInsert(DocumentsWriterFlushControl& control,
                ThreadState& state) override;
};

}  // namespace lucene::index
