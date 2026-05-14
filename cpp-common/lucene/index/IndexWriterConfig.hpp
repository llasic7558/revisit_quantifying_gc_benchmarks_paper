#pragma once

#include <memory>

#include "LiveIndexWriterConfig.hpp"

namespace lucene::analysis {
class Analyzer;
}

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexWriterConfig.
// Holds immutable configuration used to create an IndexWriter.
// Once the IndexWriter is created, changes to this object do not affect it.
// All setter methods return *this for method chaining.
//
// Phase 5 only uses: OpenMode (CREATE, APPEND, CREATE_OR_APPEND).

namespace lucene::index {

// OpenMode enum — mirrors Java IndexWriterConfig.OpenMode.
enum class OpenMode {
  CREATE,              // Creates a new index or overwrites an existing one.
  APPEND,              // Opens an existing index.
  CREATE_OR_APPEND     // Creates a new index if one does not exist; otherwise
                       // appends.
};

class IndexWriterConfig : public LiveIndexWriterConfig {
 public:
  // Default constructor — uses StandardAnalyzer.
  IndexWriterConfig();

  // Constructor taking an analyzer.
  explicit IndexWriterConfig(
      std::shared_ptr<lucene::analysis::Analyzer> analyzer);

  virtual ~IndexWriterConfig() = default;

  // -----------------------------------------------------------------------
  // Setters (return *this for chaining)
  // -----------------------------------------------------------------------

  IndexWriterConfig& setOpenMode(OpenMode m);
  IndexWriterConfig& setMergePolicy(std::shared_ptr<lucene::index::MergePolicy> mp);
  IndexWriterConfig& setMergeScheduler(std::shared_ptr<lucene::index::MergeScheduler> ms);
  IndexWriterConfig& setUseCompoundFile(bool v);
  IndexWriterConfig& setCommitOnClose(bool v);

  // -----------------------------------------------------------------------
  // Getters
  // -----------------------------------------------------------------------

  OpenMode getOpenMode() const { return openMode_; }

 private:
  OpenMode openMode_ = OpenMode::CREATE;
};

}  // namespace lucene::index
