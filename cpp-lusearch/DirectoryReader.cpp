#include "DirectoryReader.hpp"
#include "index/IndexWriter.hpp"
#include "store/FSDirectory.hpp"
#include "store/NIOFSDirectory.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"
#include "index/SegmentInfos.hpp"
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace cpplusearch {

std::shared_ptr<DirectoryReader> DirectoryReader::open(lucene::index::IndexWriter& writer) {
  // Phase 7 simplified NRT: commit then re-read from disk.
  writer.commit();

  // Recover the on-disk path from the Directory.
  auto dir = writer.getDirectory();
  auto fsdir = std::dynamic_pointer_cast<lucene::store::FSDirectory>(dir);
  if (!fsdir) {
    throw std::runtime_error(
        "DirectoryReader::open(IndexWriter): only FSDirectory-backed "
        "directories are supported");
  }
  return open(fsdir->getDirectory().string());
}

std::shared_ptr<DirectoryReader> DirectoryReader::open(const std::string& dirPath) {
  auto dir = std::make_shared<lucene::store::NIOFSDirectory>(dirPath);
  auto codec = std::make_shared<lucene::codecs::lucene95::Lucene95Codec>();
  auto codecResolver = [&codec](const std::string&) { return std::static_pointer_cast<lucene::codecs::Codec>(codec); };
  auto sis = lucene::index::SegmentInfos::readLatestCommit(dir, codecResolver);

  auto self = std::shared_ptr<DirectoryReader>(new DirectoryReader());
  for (size_t i = 0; i < static_cast<size_t>(sis->size()); ++i) {
    auto sci = sis->info(static_cast<int>(i));
    auto seg = LuceneSegmentReader::open(dir, sci);
    self->docBases_.push_back(self->totalDocs_);
    self->totalDocs_ += seg->maxDoc();
    self->segments_.push_back(std::move(seg));
  }
  return self;
}

int DirectoryReader::numDocs() const { return totalDocs_; }
int DirectoryReader::maxDoc()  const { return totalDocs_; }

int64_t DirectoryReader::docFreq(const lucene::Term& term) const {
  int64_t sum = 0;
  for (const auto& s : segments_) sum += s->docFreq(term);
  return sum;
}

int64_t DirectoryReader::totalTermFreq(const lucene::Term& term) const {
  int64_t sum = 0;
  for (const auto& s : segments_) sum += s->totalTermFreq(term);
  return sum;
}

std::optional<std::string> DirectoryReader::storedField(int globalDocId,
                                                        const std::string& field) const {
  for (size_t i = 0; i < segments_.size(); ++i) {
    int base = docBases_[i];
    int max  = base + segments_[i]->maxDoc();
    if (globalDocId >= base && globalDocId < max) {
      return segments_[i]->storedField(globalDocId - base, field);
    }
  }
  return std::nullopt;
}

}  // namespace cpplusearch
