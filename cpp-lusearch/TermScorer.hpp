#ifndef CPP_LUSEARCH_TERM_SCORER_HPP
#define CPP_LUSEARCH_TERM_SCORER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TermScorer.
// HOT: 23 samples at score() in the JFR profile. Block-max/impacts path
// (Scorer::advanceShallow, getMaxScore) intentionally stubbed — the codec
// pipeline that produces impacts is replaced by SimplifiedInvIndex.

#include "PostingsEnum.hpp"
#include "DocIdSetIterator.hpp"
#include "LeafSimScorer.hpp"
#include "Scorer.hpp"
#include <memory>
#include <utility>

namespace cpplusearch {

class TermScorer : public lucene::Scorer {
public:
    TermScorer(
        std::shared_ptr<lucene::Weight> weight,
        std::shared_ptr<PostingsEnum> postings,
        std::shared_ptr<lucene::LeafSimScorer> docScorer);

    int   docID() const override;
    int   freq() const;
    float score() override;

    lucene::DocIdSetIterator& iterator() override;

private:
    std::shared_ptr<PostingsEnum>           postings_;
    std::shared_ptr<lucene::LeafSimScorer>  docScorer_;

    // Adapter that exposes `postings_` as a lucene::DocIdSetIterator.
    class PostingsDISI : public lucene::DocIdSetIterator {
    public:
        explicit PostingsDISI(std::shared_ptr<PostingsEnum> p) : p_(std::move(p)) {}
        int     docID()   const override { return p_->docId(); }
        int     nextDoc()       override { return p_->nextDoc(); }
        int64_t cost()    const override { return p_->cost(); }
    private:
        std::shared_ptr<PostingsEnum> p_;
    };
    PostingsDISI iter_;
};

}  // namespace cpplusearch

#endif
