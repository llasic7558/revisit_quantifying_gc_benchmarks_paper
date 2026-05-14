// DocumentsWriterFlushControl.cpp
//
// Phase 5 Tasks 18-19 — see header for full documentation.

#include "DocumentsWriterFlushControl.hpp"

#include "DocumentsWriterPerThread.hpp"
#include "DocumentsWriterPerThreadPool.hpp"
#include "FlushPolicy.hpp"
#include "LiveIndexWriterConfig.hpp"
#include "ThreadState.hpp"
#include <memory>
#include <utility>

namespace lucene::index {

DocumentsWriterFlushControl::DocumentsWriterFlushControl(
    std::shared_ptr<LiveIndexWriterConfig> config,
    std::shared_ptr<DocumentsWriterPerThreadPool> pool,
    std::shared_ptr<FlushPolicy> flushPolicy)
    : config_(std::move(config)),
      pool_(std::move(pool)),
      flushPolicy_(std::move(flushPolicy)) {}

int64_t DocumentsWriterFlushControl::maxRamBytes() const {
  double ramMB = config_->getRAMBufferSizeMB();
  return static_cast<int64_t>(ramMB * 1024 * 1024);
}

void DocumentsWriterFlushControl::doAfterDocument(ThreadState& state) {
  if (!state.isInitialized()) {
    return;
  }

  // Get the number of bytes used by this DWPT.
  int64_t dwptBytes = state.dwpt->bytesUsed();

  // Update RAM accounting. If the DWPT is pending, move bytes to flushBytes.
  if (state.flushPending) {
    flushBytes_ = dwptBytes;
  } else {
    activeBytes_ = dwptBytes;
    // Ask the FlushPolicy if a flush should be triggered.
    flushPolicy_->onInsert(*this, state);
  }
}

void DocumentsWriterFlushControl::setFlushPending(ThreadState& state) {
  if (!state.isInitialized() || state.dwpt->numDocsInRAM() == 0) {
    return;
  }

  state.flushPending = true;
  // Move bytes from active to pending.
  int64_t bytes = state.dwpt->bytesUsed();
  flushBytes_ += bytes;
  activeBytes_ -= bytes;

  // Enqueue this state for flushing.
  flushQueue_.push_back(std::make_shared<ThreadState>(state));
}

std::shared_ptr<DocumentsWriterPerThread> DocumentsWriterFlushControl::nextPendingFlush() {
  if (flushQueue_.empty()) {
    return nullptr;
  }

  auto state = flushQueue_.front();
  flushQueue_.pop_front();

  if (state && state->dwpt) {
    return state->dwpt;
  }

  return nullptr;
}

void DocumentsWriterFlushControl::markForFullFlush() {
  // Phase 5: single-threaded, just mark the current ThreadState as pending.
  // In multi-threaded Java, this iterates over all active DWPTs.
  // For now, this is a no-op in Phase 5; the caller (DocumentsWriter::flushAllThreads)
  // handles the marking.
}

}  // namespace lucene::index
