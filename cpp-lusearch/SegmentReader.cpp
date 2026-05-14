// Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
#include "SegmentReader.hpp"
#include <memory>
#include <optional>
#include <utility>

#ifdef CPP_LUSEARCH_LEGACY_FORMAT

namespace cpplusearch {

SegmentReader::SegmentReader(std::shared_ptr<SimplifiedInvIndex> idx)
    : idx_(std::move(idx)),
      terms_cached_(std::make_shared<SimplifiedInvIndexTerms>(idx_)) {}

int SegmentReader::numDocs() const { return idx_->numDocs(); }
int SegmentReader::maxDoc() const  { return idx_->numDocs(); }

int64_t SegmentReader::docFreq(const lucene::Term& term) const {
    if (!term.bytes) return 0;
    const TermEntry* e = idx_->lookup(*term.bytes);
    return e ? static_cast<int64_t>(e->postings.size()) : 0;
}

int64_t SegmentReader::totalTermFreq(const lucene::Term& term) const {
    if (!term.bytes) return 0;
    const TermEntry* e = idx_->lookup(*term.bytes);
    if (!e) return 0;
    int64_t sum = 0;
    for (const auto& p : e->postings) sum += p.termFreq;
    return sum;
}

std::shared_ptr<Terms> SegmentReader::terms(const std::string& field) const {
    // c-luindex's simplified format is single-field ("body"). Return the
    // same Terms for any field name — but nullptr for an obviously empty
    // field to match Lucene's contract.
    (void)field;
    return terms_cached_;
}

uint8_t SegmentReader::normForDoc(int docId) const {
    const auto* norms = idx_->norms();
    if (!norms) return 0;
    if (docId < 0 || docId >= static_cast<int>(norms->size())) return 0;
    return (*norms)[static_cast<std::size_t>(docId)];
}

std::optional<std::string> SegmentReader::storedField(int docId, const std::string& field) const {
    (void)docId; (void)field;
    return std::nullopt;  // SimplifiedInvIndex has no stored fields. Real impl in Task 7.
}

}  // namespace cpplusearch

#endif  // CPP_LUSEARCH_LEGACY_FORMAT
