#ifndef CPP_LUSEARCH_TERM_QUERY_HPP
#define CPP_LUSEARCH_TERM_QUERY_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TermQuery.
// Nested TermWeight stays visible in the header as a friend-like public nested
// class because IndexSearcher has to be able to construct the Scorer path.
//
// HOT methods per REACHABLE_SET §5: TermQuery.createWeight, TermQuery$TermWeight.

#include "TermStates.hpp"
#include "Query.hpp"
#include "Term.hpp"
#include "Weight.hpp"
#include "Scorer.hpp"
#include "LeafSimScorer.hpp"
#include <memory>

namespace cpplusearch {

class LeafReader;  // forward

class TermQuery
    : public lucene::Query,
      public std::enable_shared_from_this<TermQuery> {
public:
    explicit TermQuery(lucene::Term term);
    TermQuery(lucene::Term term, std::shared_ptr<TermStates> prebuiltStates);

    const lucene::Term& term() const { return term_; }

    // HOT — 4 samples at .createWeight.
    std::shared_ptr<lucene::Weight> createWeight(
        IndexSearcher& searcher,
        lucene::ScoreMode scoreMode,
        float boost) override;

    std::string toString(const std::string& field) const override;

private:
    lucene::Term                    term_;
    std::shared_ptr<TermStates>     perReaderTermState_;  // null by default
};

// Nested Weight concretion. HOT via TermScorer dispatch.
class TermWeight : public lucene::Weight {
public:
    TermWeight(
        std::shared_ptr<TermQuery> parent,
        IndexSearcher& searcher,
        lucene::ScoreMode scoreMode,
        float boost,
        std::shared_ptr<TermStates> termStates);

    std::shared_ptr<lucene::Scorer> scorer(LeafReader& reader) override;

private:
    lucene::Term                            term_;
    std::shared_ptr<TermStates>             termStates_;
    std::shared_ptr<lucene::SimScorer>      simScorer_;  // null if termStates_->docFreq() == 0
    lucene::ScoreMode                       scoreMode_;
};

}  // namespace cpplusearch

#endif
