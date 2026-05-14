#ifndef CPP_LUSEARCH_QUERY_LOADER_HPP
#define CPP_LUSEARCH_QUERY_LOADER_HPP

// Mirrors c-lusearch/query.c's file-enumeration + per-line parsing.
// DaCapo lusearch lays out queries as query0000.txt, query0001.txt, ...
// each file containing one term per line.

#include <string>
#include <vector>

namespace cpplusearch {

struct QuerySet {
    std::string              filename;   // basename (e.g. "query0000.txt")
    std::vector<std::string> lines;      // one line per query (raw, pre-parse)
};

// Enumerate `query*.txt` files in directory (sorted), load up to maxSets
// files' lines. Does NOT lowercase or parse — QueryParser handles that.
std::vector<QuerySet> loadQuerySets(const std::string& queryDir, int maxSets);

}  // namespace cpplusearch

#endif
