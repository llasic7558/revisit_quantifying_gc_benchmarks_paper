#ifndef CPP_LUSEARCH_QUERY_PARSER_HPP
#define CPP_LUSEARCH_QUERY_PARSER_HPP

// Minimal QueryParser for DaCapo lusearch queries. Not a full Lucene
// QueryParser — DaCapo queries are one whitespace-delimited token per line,
// and REACHABLE_SET §(c) shows only FastCharStream.readChar is above the
// 10-sample PORT_POLICY threshold among queryparser methods. This class:
//   - reads the query string via FastCharStream (hot)
//   - trims leading/trailing ASCII whitespace
//   - lowercases (ASCII only — DaCapo queries are ASCII)
//   - if empty, returns nullptr
//   - otherwise wraps in a TermQuery bound to the default field
//
// QueryParser instances are stateful across parse() calls (fresh FastCharStream
// per parse; default-field and operator settings persist — mirrors Lucene).
// Not thread-safe — each search thread gets its own instance (Phase γ Task 8).
//
// INVARIANT: multi-token query lines silently truncate to the first token.
// DaCapo's query*.txt uses one token per line (verified against
// c-lusearch/data/queries/query0000.txt). If a future corpus introduces
// multi-token lines, BooleanQuery::createWeight will fire its Rule-3 throw —
// lift this parser to build a BooleanQuery(SHOULD…) at that point.

#include "TermQuery.hpp"
#include "Query.hpp"
#include <memory>
#include <string>

namespace cpplusearch {

class QueryParser {
public:
    explicit QueryParser(std::string defaultField);

    // Parse a single line of query text. Returns nullptr if the line is
    // empty/whitespace-only. Throws on unexpected characters (none in the
    // DaCapo lusearch corpus).
    std::shared_ptr<lucene::Query> parse(const std::string& queryText);

    const std::string& getDefaultField() const { return defaultField_; }

private:
    std::string defaultField_;
};

}  // namespace cpplusearch

#endif
