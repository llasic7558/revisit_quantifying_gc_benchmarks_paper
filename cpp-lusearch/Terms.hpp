#ifndef CPP_LUSEARCH_TERMS_HPP
#define CPP_LUSEARCH_TERMS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.Terms (abstract)
// narrowed to what the cpp-lusearch search path needs: per-term postings lookup.
//
// SimplifiedInvIndexTerms is gated behind CPP_LUSEARCH_LEGACY_FORMAT
// (Phase 3 Task 13). The Terms abstract base class is unconditional.

#include "BytesRef.hpp"
#include "SimplifiedInvIndex.hpp"
#include <cstdint>
#include <memory>

namespace cpplusearch {

class PostingsEnum;  // forward

class Terms {
public:
    virtual ~Terms() = default;
    virtual int64_t size() const = 0;
    virtual int64_t getDocCount() const = 0;
    virtual int64_t getSumTotalTermFreq() const = 0;
    virtual std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const = 0;
};

#ifdef CPP_LUSEARCH_LEGACY_FORMAT
class SimplifiedInvIndexTerms : public Terms {
public:
    explicit SimplifiedInvIndexTerms(std::shared_ptr<SimplifiedInvIndex> idx);
    int64_t size() const override;
    int64_t getDocCount() const override;
    int64_t getSumTotalTermFreq() const override;
    std::shared_ptr<PostingsEnum> postings(const lucene::BytesRef& term) const override;

private:
    std::shared_ptr<SimplifiedInvIndex> idx_;
};
#endif  // CPP_LUSEARCH_LEGACY_FORMAT

}  // namespace cpplusearch

#endif
