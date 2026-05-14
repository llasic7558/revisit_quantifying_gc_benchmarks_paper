#include "FlushByRamOrCountsPolicy.hpp"

#include "DocumentsWriterFlushControl.hpp"
#include "DocumentsWriterPerThread.hpp"
#include "LiveIndexWriterConfig.hpp"
#include "ThreadState.hpp"

namespace lucene::index {

void FlushByRamOrCountsPolicy::onInsert(DocumentsWriterFlushControl& control,
                                        ThreadState& state) {
  if (!state.isInitialized()) {
    return;
  }

  int32_t numDocs = state.dwpt->numDocsInRAM();
  int64_t ramBytes = state.dwpt->bytesUsed();

  int32_t maxBufferedDocs = indexWriterConfig_->getMaxBufferedDocs();
  double maxRamMB = indexWriterConfig_->getRAMBufferSizeMB();

  // Check doc count threshold.
  if (maxBufferedDocs > 0 && numDocs >= maxBufferedDocs) {
    control.setFlushPending(state);
    return;
  }

  // Check RAM threshold.
  if (maxRamMB > 0.0) {
    double ramMB = static_cast<double>(ramBytes) / 1024.0 / 1024.0;
    if (ramMB >= maxRamMB) {
      control.setFlushPending(state);
      return;
    }
  }
}

}  // namespace lucene::index
