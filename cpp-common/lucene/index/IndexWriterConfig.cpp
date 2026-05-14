#include "IndexWriterConfig.hpp"

#include "analysis/Analyzer.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include <memory>

namespace lucene::index {

IndexWriterConfig::IndexWriterConfig()
    : IndexWriterConfig(
          std::make_shared<lucene::analysis::WhitespaceAnalyzer>()) {}

IndexWriterConfig::IndexWriterConfig(
    std::shared_ptr<lucene::analysis::Analyzer> analyzer)
    : LiveIndexWriterConfig(analyzer) {}

IndexWriterConfig& IndexWriterConfig::setOpenMode(OpenMode m) {
  openMode_ = m;
  return *this;
}

IndexWriterConfig& IndexWriterConfig::setMergePolicy(
    std::shared_ptr<lucene::index::MergePolicy> mp) {
  LiveIndexWriterConfig::setMergePolicy(mp);
  return *this;
}

IndexWriterConfig& IndexWriterConfig::setMergeScheduler(
    std::shared_ptr<lucene::index::MergeScheduler> ms) {
  LiveIndexWriterConfig::setMergeScheduler(ms);
  return *this;
}

IndexWriterConfig& IndexWriterConfig::setUseCompoundFile(bool v) {
  LiveIndexWriterConfig::setUseCompoundFile(v);
  return *this;
}

IndexWriterConfig& IndexWriterConfig::setCommitOnClose(bool v) {
  LiveIndexWriterConfig::setCommitOnClose(v);
  return *this;
}

}  // namespace lucene::index
