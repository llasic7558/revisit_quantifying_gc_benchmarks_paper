#ifndef CPP_LUSEARCH_SEGMENT_READER_HPP
#define CPP_LUSEARCH_SEGMENT_READER_HPP

// Concrete LeafReader backed by SimplifiedInvIndex. One "segment" == one
// c-luindex binary index.
//
// Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
// Phase 3 production code uses LuceneSegmentReader instead.
// Phase 9 will delete this file entirely per the design spec.

#include "LeafReader.hpp"
#include "SimplifiedInvIndex.hpp"

#ifdef CPP_LUSEARCH_LEGACY_FORMAT

#include <memory>
#include <optional>
#include <string>

namespace cpplusearch {

class SegmentReader : public LeafReader {
public:
    explicit SegmentReader(std::shared_ptr<SimplifiedInvIndex> idx);

    int numDocs() const override;
    int maxDoc() const override;
    int64_t docFreq(const lucene::Term& term) const override;
    int64_t totalTermFreq(const lucene::Term& term) const override;
    std::shared_ptr<Terms> terms(const std::string& field) const override;

    // Accessor for the underlying index — useful for CollectionStatistics
    // construction in IndexSearcher (Phase γ).
    const SimplifiedInvIndex& rawIndex() const { return *idx_; }

    // Norm byte for a given doc_id (for BM25 scoring).
    // Returns 0 if norms.bin was absent or doc_id is out of range.
    uint8_t normForDoc(int docId) const;

    // LeafReader abstract override. Delegates to the single-field normForDoc
    // (SimplifiedInvIndex has one field only).
    uint8_t normForDoc(const std::string& /*field*/, int docId) const override {
        return normForDoc(docId);
    }

    // Stored fields are not available in SimplifiedInvIndex. Always returns nullopt.
    // Real implementation deferred to Task 7.
    std::optional<std::string> storedField(int docId, const std::string& field) const override;

private:
    std::shared_ptr<SimplifiedInvIndex> idx_;
    std::shared_ptr<Terms> terms_cached_;  // single shared Terms instance
};

}  // namespace cpplusearch

#endif  // CPP_LUSEARCH_LEGACY_FORMAT
#endif  // CPP_LUSEARCH_SEGMENT_READER_HPP
