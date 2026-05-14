#ifndef CPP_LUSEARCH_BOOLEAN_QUERY_HPP
#define CPP_LUSEARCH_BOOLEAN_QUERY_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.BooleanQuery.
// STUB per PORT_POLICY.md Rule 3: not reached on DaCapo lusearch default.

#include "BooleanClause.hpp"
#include "Query.hpp"
#include <memory>
#include <vector>

namespace cpplusearch {

class IndexSearcher;  // forward

class BooleanQuery
    : public lucene::Query,
      public std::enable_shared_from_this<BooleanQuery> {
public:
    class Builder {
    public:
        Builder& add(std::shared_ptr<lucene::Query> q, lucene::Occur occur);
        Builder& add(const lucene::BooleanClause& clause);
        std::shared_ptr<BooleanQuery> build();
    private:
        std::vector<lucene::BooleanClause> clauses_;
    };

    const std::vector<lucene::BooleanClause>& clauses() const { return clauses_; }

    // Rule 3 stub — throws.
    std::shared_ptr<lucene::Weight> createWeight(
        IndexSearcher& searcher,
        lucene::ScoreMode scoreMode,
        float boost) override;

    std::string toString(const std::string& field) const override;

private:
    explicit BooleanQuery(std::vector<lucene::BooleanClause> clauses);
    std::vector<lucene::BooleanClause> clauses_;
};

}  // namespace cpplusearch

#endif
