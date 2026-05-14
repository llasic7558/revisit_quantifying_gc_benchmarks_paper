// Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
#include "PostingsEnum.hpp"

#ifdef CPP_LUSEARCH_LEGACY_FORMAT

namespace cpplusearch {

SimplifiedInvIndexPostingsEnum::SimplifiedInvIndexPostingsEnum(const TermEntry* entry)
    : entry_(entry), cur_idx_(-1), cur_doc_(-1), cur_freq_(0) {}

int SimplifiedInvIndexPostingsEnum::docId() const {
    return cur_doc_;
}

int SimplifiedInvIndexPostingsEnum::nextDoc() {
    ++cur_idx_;
    if (cur_idx_ >= static_cast<int>(entry_->postings.size())) {
        cur_doc_  = NO_MORE_DOCS;
        cur_freq_ = 0;
        return NO_MORE_DOCS;
    }
    const Posting& p = entry_->postings[static_cast<size_t>(cur_idx_)];
    cur_doc_  = static_cast<int>(p.docId);
    cur_freq_ = static_cast<int>(p.termFreq);
    return cur_doc_;
}

int SimplifiedInvIndexPostingsEnum::freq() const {
    return cur_freq_;
}

int64_t SimplifiedInvIndexPostingsEnum::cost() const {
    return static_cast<int64_t>(entry_->postings.size());
}

}  // namespace cpplusearch

#endif  // CPP_LUSEARCH_LEGACY_FORMAT
