#ifndef CPP_LUSEARCH_POSTINGS_ENUM_HPP
#define CPP_LUSEARCH_POSTINGS_ENUM_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.PostingsEnum (abstract)
// narrowed to docId/nextDoc/freq — the only methods used by BM25Similarity
// and TopScoreDocCollector in the cpp-lusearch search path.
//
// SimplifiedInvIndexPostingsEnum is gated behind CPP_LUSEARCH_LEGACY_FORMAT
// (Phase 3 Task 13). The PostingsEnum abstract base class is unconditional.

#include "SimplifiedInvIndex.hpp"
#include <cstdint>

namespace cpplusearch {

class PostingsEnum {
public:
    // Sentinel returned by nextDoc() once the iterator is exhausted.
    static constexpr int NO_MORE_DOCS = 0x7FFFFFFF;  // Integer.MAX_VALUE

    virtual ~PostingsEnum() = default;

    // Current document id. Returns -1 before first nextDoc(), NO_MORE_DOCS
    // after exhaustion.
    virtual int docId() const = 0;

    // Advance to the next document. Returns new docId() or NO_MORE_DOCS.
    virtual int nextDoc() = 0;

    // Term frequency in the current document (valid only after nextDoc()
    // returns a real doc id, i.e. not -1 and not NO_MORE_DOCS).
    virtual int freq() const = 0;

    // Upper bound on the number of documents that may be visited.
    virtual int64_t cost() const = 0;
};

#ifdef CPP_LUSEARCH_LEGACY_FORMAT
// Concrete implementation backed by a TermEntry from SimplifiedInvIndex.
class SimplifiedInvIndexPostingsEnum : public PostingsEnum {
public:
    explicit SimplifiedInvIndexPostingsEnum(const TermEntry* entry);

    int docId() const override;
    int nextDoc() override;
    int freq() const override;
    int64_t cost() const override;

private:
    const TermEntry* entry_;   // non-owning; lifetime tied to the index
    int              cur_idx_; // index into entry_->postings; -1 = before start
    int              cur_doc_; // cached docId for current position
    int              cur_freq_;
};
#endif  // CPP_LUSEARCH_LEGACY_FORMAT

}  // namespace cpplusearch

#endif
