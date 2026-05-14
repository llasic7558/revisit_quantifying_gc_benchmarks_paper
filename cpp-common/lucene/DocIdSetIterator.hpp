#ifndef CPP_COMMON_LUCENE_DOC_ID_SET_ITERATOR_HPP
#define CPP_COMMON_LUCENE_DOC_ID_SET_ITERATOR_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.DocIdSetIterator.
// Abstract. Phase γ concretions: PostingsEnum (already in cpp-lusearch).

#include <cstdint>

namespace lucene {

class DocIdSetIterator {
public:
    static constexpr int NO_MORE_DOCS = 0x7FFFFFFF;  // Integer.MAX_VALUE

    virtual ~DocIdSetIterator() = default;

    // Current doc id (-1 before first nextDoc, NO_MORE_DOCS after exhaustion).
    virtual int docID() const = 0;

    // Advance to the next doc; returns new docID or NO_MORE_DOCS.
    virtual int nextDoc() = 0;

    // Advance to the first doc >= target; returns docID or NO_MORE_DOCS.
    // Default slow-path implementation calls nextDoc until docID >= target.
    virtual int advance(int target);

    // Upper bound on remaining docs (used by Scorer schedulers).
    virtual int64_t cost() const = 0;
};

}  // namespace lucene

#endif
