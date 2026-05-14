// Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
#include "Terms.hpp"
#include "PostingsEnum.hpp"
#include <memory>
#include <utility>

#ifdef CPP_LUSEARCH_LEGACY_FORMAT

namespace cpplusearch {

SimplifiedInvIndexTerms::SimplifiedInvIndexTerms(std::shared_ptr<SimplifiedInvIndex> idx)
    : idx_(std::move(idx)) {}

int64_t SimplifiedInvIndexTerms::size() const {
    return idx_->numTerms();
}

int64_t SimplifiedInvIndexTerms::getDocCount() const {
    // All terms cover the same document set in c-luindex's simplified format
    // (we don't track per-term doc coverage separately). Return numDocs as
    // a conservative approximation. Phase β's CollectionStatistics will use
    // this; BM25 treats it as an upper bound for IDF.
    return idx_->numDocs();
}

int64_t SimplifiedInvIndexTerms::getSumTotalTermFreq() const {
    return idx_->sumTotalTermFreq();
}

std::shared_ptr<PostingsEnum>
SimplifiedInvIndexTerms::postings(const lucene::BytesRef& term) const {
    const TermEntry* entry = idx_->lookup(term);
    if (!entry) return nullptr;
    return std::make_shared<SimplifiedInvIndexPostingsEnum>(entry);
}

}  // namespace cpplusearch

#endif  // CPP_LUSEARCH_LEGACY_FORMAT
