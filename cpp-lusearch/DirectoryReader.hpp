#ifndef CPP_LUSEARCH_DIRECTORY_READER_HPP
#define CPP_LUSEARCH_DIRECTORY_READER_HPP

#include "IndexReader.hpp"
#include "LuceneSegmentReader.hpp"
#include <memory>
#include <string>
#include <vector>
#include <optional>

namespace lucene::index {
class IndexWriter;
}  // namespace lucene::index

namespace cpplusearch {

class DirectoryReader : public IndexReader {
 public:
  static std::shared_ptr<DirectoryReader> open(const std::string& dirPath);

  /**
   * Phase 7 NRT-style entry point (simplified): commit the writer, then
   * reopen the directory from disk.  The writer must still be open.
   */
  static std::shared_ptr<DirectoryReader> open(lucene::index::IndexWriter& writer);

  ~DirectoryReader() override = default;

  int numDocs() const override;
  int maxDoc()  const override;
  int64_t docFreq(const lucene::Term& term) const override;
  int64_t totalTermFreq(const lucene::Term& term) const override;
  std::optional<std::string> storedField(int globalDocId, const std::string& field) const override;

  const std::vector<std::shared_ptr<LuceneSegmentReader>>& leaves() const { return segments_; }
  // docBases[i] = first global docID in segments_[i]. segments[i] holds
  // [docBase[i], docBase[i] + segments_[i]->maxDoc()).
  const std::vector<int>& docBases() const { return docBases_; }

 private:
  DirectoryReader() = default;
  std::vector<std::shared_ptr<LuceneSegmentReader>> segments_;
  std::vector<int>                                  docBases_;
  int                                               totalDocs_ = 0;
};

}  // namespace cpplusearch

#endif
