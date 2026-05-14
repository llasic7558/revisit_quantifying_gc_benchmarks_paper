#pragma once

#include <cstdint>
#include <memory>

namespace lucene::analysis {
class Analyzer;
}

namespace lucene::index {
class MergePolicy;
class MergeScheduler;
}

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.LiveIndexWriterConfig.
// Holds a mutable bag of settings that can be changed on a live IndexWriter
// instance. Phase 5 uses: maxBufferedDocs, RAMBufferSizeMB, analyzer.
// Phase 7 adds: mergePolicy, mergeScheduler, useCompoundFile, commitOnClose.

namespace lucene::index {

class LiveIndexWriterConfig {
 public:
  // Constructor: takes a required analyzer.
  explicit LiveIndexWriterConfig(
      std::shared_ptr<lucene::analysis::Analyzer> analyzer);

  virtual ~LiveIndexWriterConfig() = default;

  // -----------------------------------------------------------------------
  // Setters (return *this for chaining)
  // -----------------------------------------------------------------------

  LiveIndexWriterConfig& setMaxBufferedDocs(int32_t v);
  LiveIndexWriterConfig& setRAMBufferSizeMB(double mb);
  LiveIndexWriterConfig& setMergePolicy(std::shared_ptr<lucene::index::MergePolicy> mp);
  LiveIndexWriterConfig& setMergeScheduler(std::shared_ptr<lucene::index::MergeScheduler> ms);
  LiveIndexWriterConfig& setUseCompoundFile(bool v);
  LiveIndexWriterConfig& setCommitOnClose(bool v);

  // -----------------------------------------------------------------------
  // Getters
  // -----------------------------------------------------------------------

  std::shared_ptr<lucene::analysis::Analyzer> getAnalyzer() const {
    return analyzer_;
  }

  int32_t getMaxBufferedDocs() const { return maxBufferedDocs_; }

  double getRAMBufferSizeMB() const { return ramBufferSizeMB_; }

  std::shared_ptr<lucene::index::MergePolicy> getMergePolicy() const {
    return mergePolicy_;
  }

  std::shared_ptr<lucene::index::MergeScheduler> getMergeScheduler() const {
    return mergeScheduler_;
  }

  bool getUseCompoundFile() const { return useCompoundFile_; }

  bool getCommitOnClose() const { return commitOnClose_; }

 protected:
  std::shared_ptr<lucene::analysis::Analyzer> analyzer_;
  int32_t maxBufferedDocs_ = -1;  // Default: DISABLE_AUTO_FLUSH (-1)
  double ramBufferSizeMB_ = 16.0;  // Default: 16.0 MB
  std::shared_ptr<lucene::index::MergePolicy> mergePolicy_;
  std::shared_ptr<lucene::index::MergeScheduler> mergeScheduler_;
  bool useCompoundFile_ = false;
  bool commitOnClose_ = true;
};

}  // namespace lucene::index
