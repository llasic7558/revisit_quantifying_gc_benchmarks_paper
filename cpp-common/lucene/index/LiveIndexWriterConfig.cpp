#include "LiveIndexWriterConfig.hpp"

#include <stdexcept>
#include <memory>

#include "analysis/Analyzer.hpp"
#include "MergePolicy.hpp"
#include "NoMergePolicy.hpp"
#include "MergeScheduler.hpp"
#include "SerialMergeScheduler.hpp"

namespace lucene::index {

LiveIndexWriterConfig::LiveIndexWriterConfig(
    std::shared_ptr<lucene::analysis::Analyzer> analyzer)
    : analyzer_(analyzer),
      mergePolicy_(NoMergePolicy::INSTANCE()),
      mergeScheduler_(std::make_shared<SerialMergeScheduler>()) {
  // Verify analyzer is not null (mirrors Java requirement).
  if (!analyzer_) {
    throw std::invalid_argument("analyzer must not be null");
  }
}

LiveIndexWriterConfig& LiveIndexWriterConfig::setMaxBufferedDocs(int32_t v) {
  maxBufferedDocs_ = v;
  return *this;
}

LiveIndexWriterConfig& LiveIndexWriterConfig::setRAMBufferSizeMB(double mb) {
  ramBufferSizeMB_ = mb;
  return *this;
}

LiveIndexWriterConfig& LiveIndexWriterConfig::setMergePolicy(
    std::shared_ptr<lucene::index::MergePolicy> mp) {
  mergePolicy_ = mp;
  return *this;
}

LiveIndexWriterConfig& LiveIndexWriterConfig::setMergeScheduler(
    std::shared_ptr<lucene::index::MergeScheduler> ms) {
  mergeScheduler_ = ms;
  return *this;
}

LiveIndexWriterConfig& LiveIndexWriterConfig::setUseCompoundFile(bool v) {
  useCompoundFile_ = v;
  return *this;
}

LiveIndexWriterConfig& LiveIndexWriterConfig::setCommitOnClose(bool v) {
  commitOnClose_ = v;
  return *this;
}

}  // namespace lucene::index
