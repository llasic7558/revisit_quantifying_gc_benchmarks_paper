#ifndef CPP_LUSEARCH_LUCENE_SEGMENT_READER_HPP
#define CPP_LUSEARCH_LUCENE_SEGMENT_READER_HPP

#include "LeafReader.hpp"
#include "Term.hpp"
#include <memory>
#include <optional>
#include <string>

namespace lucene::store { class Directory; }
namespace lucene::index {
class FieldInfos;
class SegmentCommitInfo;
}
namespace lucene::codecs::blocktree { class BlockTreeTermsReader; }
namespace lucene::codecs::lucene90 { class Lucene90NormsProducer; }
namespace lucene::codecs::lucene90::compressing { class Lucene90CompressingStoredFieldsReader; }

namespace cpplusearch {

class LuceneSegmentReader : public LeafReader {
 public:
  static std::shared_ptr<LuceneSegmentReader> open(
      std::shared_ptr<lucene::store::Directory> dir,
      std::shared_ptr<lucene::index::SegmentCommitInfo> sci);

  ~LuceneSegmentReader() override = default;

  int numDocs() const override;
  int maxDoc()  const override;
  int64_t docFreq(const lucene::Term& term) const override;
  int64_t totalTermFreq(const lucene::Term& term) const override;
  std::shared_ptr<Terms> terms(const std::string& field) const override;
  std::optional<std::string> storedField(int docId, const std::string& field) const override;

  // Per-field, per-doc norm byte. Returns 0 if the field has no norms or the
  // doc lies outside the segment. Implements LeafReader::normForDoc.
  uint8_t normForDoc(const std::string& field, int docId) const override;

 private:
  LuceneSegmentReader() = default;

  std::shared_ptr<lucene::store::Directory>                                                   dir_;
  std::shared_ptr<lucene::index::SegmentCommitInfo>                                           sci_;
  std::shared_ptr<lucene::index::FieldInfos>                                                  fieldInfos_;
  std::shared_ptr<lucene::codecs::blocktree::BlockTreeTermsReader>                            terms_;
  std::shared_ptr<lucene::codecs::lucene90::Lucene90NormsProducer>                            norms_;
  std::shared_ptr<lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsReader> stored_;
};

}  // namespace cpplusearch

#endif
