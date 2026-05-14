#include "SerialMergeScheduler.hpp"
#include "MergePolicy.hpp"

namespace lucene::index {

void SerialMergeScheduler::merge(IndexWriter& /* writer */,
                                  MergePolicy::MergeTrigger /* trigger */) {
  // No-op in Phase 7. With NoMergePolicy, this is never called.
  // In Phase 8+ with real merging, this would iterate through
  // the merge queue and execute merges sequentially.
}

void SerialMergeScheduler::close() {
  // No-op in Phase 7.
}

}  // namespace lucene::index
