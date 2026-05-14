#ifndef CPP_COMMON_LUCENE_QUERY_HPP
#define CPP_COMMON_LUCENE_QUERY_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.Query.
// Abstract base narrowed to the Phase γ search path:
//   - createWeight(searcher, scoreMode, boost) — every Query must implement
//   - toString(field) — Java has it; we keep as a debug hook
//   - equals/hashCode — NOT ported (no QueryCache in cpp-lusearch)
//   - rewrite/visit — NOT ported (Phase γ queries don't rewrite)

#include "ScoreMode.hpp"
#include <memory>
#include <string>

namespace cpplusearch { class IndexSearcher; }  // forward — Phase γ Task 6

namespace lucene {

class Weight;  // forward — Phase γ Task 2

class Query {
public:
    virtual ~Query() = default;

    // Build a Weight for this query against the given searcher.
    virtual std::shared_ptr<Weight> createWeight(
        cpplusearch::IndexSearcher& searcher,
        ScoreMode scoreMode,
        float boost) = 0;

    // Debug string. field="" means "no default field".
    virtual std::string toString(const std::string& field) const = 0;

    std::string toString() const { return toString(""); }
};

}  // namespace lucene

#endif
