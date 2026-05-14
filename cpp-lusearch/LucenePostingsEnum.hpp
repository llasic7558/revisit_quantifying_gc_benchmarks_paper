#ifndef CPP_LUSEARCH_LUCENE_POSTINGS_ENUM_HPP
#define CPP_LUSEARCH_LUCENE_POSTINGS_ENUM_HPP

#include "PostingsEnum.hpp"
#include "index/PostingsEnum.hpp"   // cpp-common abstract — namespace lucene::index
#include <memory>

namespace cpplusearch {

// Adapter: wraps a cpp-common lucene::index::PostingsEnum (returned by
// Lucene90PostingsReader/BlockTreeTermsReader) as a cpplusearch::PostingsEnum.
class LucenePostingsEnum : public PostingsEnum {
 public:
  explicit LucenePostingsEnum(std::unique_ptr<lucene::index::PostingsEnum> inner);

  int     docId()   const override;
  int     nextDoc() override;
  int     freq()    const override;
  int64_t cost()    const override;

 private:
  std::unique_ptr<lucene::index::PostingsEnum> inner_;
};

}  // namespace cpplusearch

#endif
