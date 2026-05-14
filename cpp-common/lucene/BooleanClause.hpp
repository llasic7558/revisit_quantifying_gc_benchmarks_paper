#ifndef CPP_COMMON_LUCENE_BOOLEAN_CLAUSE_HPP
#define CPP_COMMON_LUCENE_BOOLEAN_CLAUSE_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.BooleanClause.
// Immutable (Query, Occur) pair. DaCapo lusearch default produces only
// TermQueries — BooleanClause is structurally present but unreached in hot
// paths (REACHABLE_SET.md §(e) marks BooleanQuery/Clause as n/a-struct).

#include "Query.hpp"
#include <memory>
#include <utility>

namespace lucene {

enum class Occur {
    MUST,
    SHOULD,
    MUST_NOT,
    FILTER
};

class BooleanClause {
public:
    std::shared_ptr<Query> query;
    Occur                  occur;

    BooleanClause(std::shared_ptr<Query> q, Occur o)
        : query(std::move(q)), occur(o) {}
};

}  // namespace lucene

#endif
