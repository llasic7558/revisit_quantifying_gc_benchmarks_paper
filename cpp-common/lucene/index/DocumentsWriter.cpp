// DocumentsWriter.cpp
//
// Phase 5 Tasks 18-19 — see header for full documentation.

#include "DocumentsWriter.hpp"

#include <sstream>
#include <memory>
#include <optional>
#include <utility>

#include "../document/Document.hpp"
#include "DocumentsWriterFlushControl.hpp"
#include "DocumentsWriterPerThread.hpp"
#include "DocumentsWriterPerThreadPool.hpp"
#include "FlushByRamOrCountsPolicy.hpp"
#include "LiveIndexWriterConfig.hpp"
#include "ThreadState.hpp"

namespace lucene::index {

DocumentsWriter::DocumentsWriter(int32_t indexCreatedVersionMajor,
                                 std::shared_ptr<lucene::store::Directory> directory,
                                 std::shared_ptr<LiveIndexWriterConfig> config)
    : indexCreatedVersionMajor_(indexCreatedVersionMajor),
      directory_(std::move(directory)),
      config_(std::move(config)) {
  // Create the DWPT pool (single-threaded Phase 5).
  pool_ = std::make_shared<DocumentsWriterPerThreadPool>();

  // Create the default flush policy.
  flushPolicy_ = std::make_shared<FlushByRamOrCountsPolicy>();
  flushPolicy_->init(config_);

  // Create the flush control.
  flushControl_ = std::make_shared<DocumentsWriterFlushControl>(
      config_, pool_, flushPolicy_);
}

std::optional<FlushedSegment> DocumentsWriter::updateDocument(
    const lucene::document::Document& doc) {
  // Phase 5: single-threaded. Get the one ThreadState.
  auto state = pool_->getAndLock();
  if (!state) {
    return std::nullopt;
  }

  try {
    // Ensure the DWPT is initialized.
    ensureDWPT(*state);

    // Process the document through the DWPT.
    state->dwpt->updateDocument(doc);

    // Update RAM accounting and check flush policy.
    flushControl_->doAfterDocument(*state);

    // Check if a DWPT is now pending flush.
    auto pendingDwpt = flushControl_->nextPendingFlush();
    if (pendingDwpt) {
      // Flush the pending DWPT synchronously.
      auto seg = pendingDwpt->flush();
      numSegmentsCreated_++;

      // Clear the ThreadState's DWPT so a fresh one will be created on the next add.
      state->dwpt = nullptr;
      state->flushPending = false;

      pool_->release(state);
      return {seg};
    }

    pool_->release(state);
    return std::nullopt;
  } catch (...) {
    // On exception, ensure state is released and re-throw.
    if (state) {
      pool_->release(state);
    }
    throw;
  }
}

std::vector<FlushedSegment> DocumentsWriter::flushAllThreads() {
  std::vector<FlushedSegment> segments;

  auto state = pool_->getAndLock();
  if (!state) {
    return segments;
  }

  try {
    // Mark all DWPTs as pending.
    flushControl_->markForFullFlush();

    // If this ThreadState has a DWPT, mark it as pending.
    if (state->isInitialized() && state->dwpt->numDocsInRAM() > 0) {
      flushControl_->setFlushPending(*state);
    }

    // Drain all pending flushes.
    auto result = drainPending();

    // Reset the ThreadState's DWPT so the next call to flushAllThreads / addDocument
    // creates a fresh DWPT for the next segment.  Without this, a second commit()
    // would re-flush the same (already-flushed) DWPT and hit the
    // "maxDoc was already set" assertion in SegmentInfo::setMaxDoc().
    state->dwpt = nullptr;
    state->flushPending = false;

    pool_->release(state);
    return result;
  } catch (...) {
    if (state) {
      pool_->release(state);
    }
    throw;
  }
}

void DocumentsWriter::ensureDWPT(ThreadState& state) {
  if (state.isInitialized()) {
    return;
  }

  // Generate a segment name: _0, _1, _2, ...
  std::ostringstream oss;
  oss << "_" << segmentCounter_++;
  std::string segmentName = oss.str();

  // Create a fresh DWPT.
  state.dwpt = std::make_shared<DocumentsWriterPerThread>(
      indexCreatedVersionMajor_,
      segmentName,
      directory_,
      config_);
}

std::vector<FlushedSegment> DocumentsWriter::drainPending() {
  std::vector<FlushedSegment> segments;

  std::shared_ptr<DocumentsWriterPerThread> pendingDwpt;
  while ((pendingDwpt = flushControl_->nextPendingFlush()) != nullptr) {
    auto seg = pendingDwpt->flush();
    segments.push_back(seg);
    numSegmentsCreated_++;
  }

  return segments;
}

}  // namespace lucene::index
