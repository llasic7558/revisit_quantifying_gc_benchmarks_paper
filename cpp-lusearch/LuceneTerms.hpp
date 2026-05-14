#ifndef CPP_LUSEARCH_LUCENE_TERMS_HPP
#define CPP_LUSEARCH_LUCENE_TERMS_HPP

#include "Terms.hpp"
#include "codecs/blocktree/FieldReader.hpp"
#include <memory>

namespace cpplusearch {

// Adapts a cpp-common lucene::codecs::blocktree::FieldReader as a
// cpplusearch::Terms.  Used by LuceneSegmentReader::terms(field).
class LuceneTerms : public Terms {
 public:
  explicit LuceneTerms(std::shared_ptr<lucene::codecs::blocktree::FieldReader> field);

  int64_t size() const override;
  int64_t getDocCount() const override;
  int64_t getSumTotalTermFreq() const override;
  std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const override;

  // Debug accessor — expose the underlying FieldReader.
  std::shared_ptr<lucene::codecs::blocktree::FieldReader> rawField() const { return field_; }

 private:
  std::shared_ptr<lucene::codecs::blocktree::FieldReader> field_;
};

}  // namespace cpplusearch

#endif
