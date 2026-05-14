#include "NoMergePolicy.hpp"
#include <memory>

namespace lucene::index {

// Static singleton instance
std::shared_ptr<NoMergePolicy> NoMergePolicy::instance_ = nullptr;

std::shared_ptr<NoMergePolicy> NoMergePolicy::INSTANCE() {
  if (!instance_) {
    instance_ = std::shared_ptr<NoMergePolicy>(new NoMergePolicy());
  }
  return instance_;
}

std::shared_ptr<MergePolicy::MergeSpecification> NoMergePolicy::findMerges(
    MergeTrigger /* trigger */,
    std::shared_ptr<SegmentInfos> /* infos */,
    IndexWriter& /* writer */) {
  return nullptr;
}

std::shared_ptr<MergePolicy::MergeSpecification> NoMergePolicy::findForcedMerges(
    std::shared_ptr<SegmentInfos> /* infos */,
    int32_t /* maxSegmentCount */,
    IndexWriter& /* writer */) {
  return nullptr;
}

std::shared_ptr<MergePolicy::MergeSpecification> NoMergePolicy::findForcedDeletesMerges(
    std::shared_ptr<SegmentInfos> /* infos */,
    IndexWriter& /* writer */) {
  return nullptr;
}

}  // namespace lucene::index
